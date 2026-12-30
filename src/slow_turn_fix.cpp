// Slow turn fix for Empire: Total War 1.5.0.0 (Steam), loaded as a dinput8.dll proxy.
//
// The bug: the game keeps its narrow strings in one memory block per thread. When the block is full, the game
// tidies it, which walks every entry, and it makes the block bigger only if tidying freed nothing at all. Names of
// rebuilt interface parts pile up in the block turn after turn (millions in a long session). Once it is nearly
// full, tidying frees a few bytes, they are used up at once, and the game tidies again for almost every new
// string. One AI turn can then take minutes, which looks like a freeze.
//
// The fix: if the block is still more than three quarters full after tidying, double it right away, the same way
// the game does it.
//
// Nothing is changed unless Empire.exe has exactly the expected code at the patched place.

#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <share.h>

typedef unsigned int u32;

// ---------------------------------------------------------------- log (empire_slow_turn_fix.log next to the DLL)
static CRITICAL_SECTION g_logLock;
static FILE* g_log = nullptr;

static void Log(const char* fmt, ...)
{
    EnterCriticalSection(&g_logLock);
    if (g_log) {
        SYSTEMTIME t; GetLocalTime(&t);
        fprintf(g_log, "[%04d-%02d-%02d %02d:%02d:%02d] ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
        fputc('\n', g_log);
        fflush(g_log);
    }
    LeaveCriticalSection(&g_logLock);
}

static void OpenLog(HMODULE self)
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    wchar_t* slash = wcsrchr(path, L'\\');
    if (slash) wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - path), L"empire_slow_turn_fix.log");
    g_log = _wfsopen(path, L"w", _SH_DENYWR);
}

// ---------------------------------------------------------------- real dinput8.dll (forwarding)
typedef HRESULT(WINAPI* DirectInput8Create_t)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
static HMODULE g_realDll = nullptr;
static DirectInput8Create_t g_realCreate = nullptr;

static bool LoadRealDll()
{
    if (g_realDll) return true;
    wchar_t path[MAX_PATH];
    GetSystemDirectoryW(path, MAX_PATH);           // SysWOW64 for a 32-bit process
    wcscat_s(path, L"\\dinput8.dll");
    g_realDll = LoadLibraryW(path);
    if (!g_realDll) { Log("ERROR: could not load the system dinput8.dll"); return false; }
    g_realCreate = (DirectInput8Create_t)GetProcAddress(g_realDll, "DirectInput8Create");
    return g_realCreate != nullptr;
}

extern "C" HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE inst, DWORD ver, REFIID riid, LPVOID* out, LPUNKNOWN outer)
{
    if (!LoadRealDll()) return E_FAIL;
    return g_realCreate(inst, ver, riid, out, outer);
}

// ---------------------------------------------------------------- game addresses (Empire.exe 1.5.0.0, base 0x400000)
// The addresses below are for an Empire.exe loaded at 0x400000, its preferred address. The Steam exe allows Windows to
// load it elsewhere (ASLR), and then everything in it moves by the same distance.
static const u32 EXE_BASE = (u32)GetModuleHandleW(nullptr);
static u32 At(u32 address) { return address - 0x00400000 + EXE_BASE; }
// 004B8A00 allocates a string. When the block is full it calls the tidy routine 004B9F70 (at 004B8A28).
// The thread's store is in the TLS slot whose index is at 0132EB60.
static const u32 TIDY_CALL = At(0x004B8A28), TIDY_FN = At(0x004B9F70), STORE_TLS_INDEX = At(0x0132EB60);
static const BYTE CODE_BEFORE[] = { 0x3B, 0x08, 0x0F, 0x82, 0x3E, 0x01, 0x00, 0x00, 0x6A, 0x00 };
static const u32 MAX_GROW_FROM = 0x10000000;       // never double a block of 256 MB or more

struct Entry { BYTE* text; WORD len, room; int refs; };
struct Store { u32 cap; BYTE *start, *cur, *end, *settled; u32 pad[3]; Entry* entries; u32 count; };

// ---------------------------------------------------------------- the fix
typedef void (__cdecl* TidyFn_t)(int);
static TidyFn_t g_tidy = nullptr;       // what the call went to before: TIDY_FN, or another mod's wrapper around it

static void Grow(Store* s)
{
    u32 cap = s->cap * 2;
    BYTE* old = s->start;
    BYTE* b = (BYTE*)HeapAlloc(GetProcessHeap(), 0, cap);
    if (!b) { Log("no memory for a %u byte text store, left as it is", cap); return; }
    memcpy(b, old, s->end - old);
    for (u32 i = 0; i < s->count; i++)
        if (s->entries[i].refs >= 0) s->entries[i].text = b + (s->entries[i].text - old);
    s->cur = b + (s->cur - old);
    s->settled = b + (s->settled - old);
    s->start = b; s->cap = cap; s->end = b + cap;
    HeapFree(GetProcessHeap(), 0, old);
    if (cap >= 0x100000) Log("text store enlarged to %u bytes (%u entries)", cap, s->count);
}

static void __cdecl TidyAndGrow(int how)
{
    g_tidy(how);
    Store* s = (Store*)TlsGetValue(*(DWORD*)STORE_TLS_INDEX);
    if (s && s->end == s->start + s->cap && s->cap < MAX_GROW_FROM && (u32)(s->cur - s->start) > s->cap / 4 * 3) Grow(s);
}

static bool CodeIsExpected()
{
    __try {
        const BYTE* c = (const BYTE*)TIDY_CALL;
        return !memcmp(c - sizeof CODE_BEFORE, CODE_BEFORE, sizeof CODE_BEFORE) && c[0] == 0xE8;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static void InstallFix()
{
    if (!CodeIsExpected()) {
        Log("Empire.exe is not the expected 1.5.0.0 build (or another mod changed this place): fix NOT active, game unchanged");
        return;
    }
    u32 target = TIDY_CALL + 5 + *(const int*)(TIDY_CALL + 1);
    if (target != TIDY_FN) Log("another mod already redirects this call (to %08X), building on it", target);
    g_tidy = (TidyFn_t)target;
    DWORD old;
    if (!VirtualProtect((void*)TIDY_CALL, 5, PAGE_EXECUTE_READWRITE, &old)) { Log("could not patch: fix NOT active"); return; }
    *(int*)(TIDY_CALL + 1) = (int)((u32)TidyAndGrow - (TIDY_CALL + 5));
    VirtualProtect((void*)TIDY_CALL, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)TIDY_CALL, 5);
    Log("fix active");
}

BOOL WINAPI DllMain(HMODULE self, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        InitializeCriticalSection(&g_logLock);
        OpenLog(self);
        Log("Empire slow turn fix 1.1 loaded");
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const wchar_t* base = wcsrchr(exe, L'\\'); base = base ? base + 1 : exe;
        if (_wcsicmp(base, L"Empire.exe") == 0) {
            Log("Empire.exe loaded at %08X", EXE_BASE);
            InstallFix();
        }
        else Log("host is %ls, not Empire.exe: only forwarding DirectInput", base);
    }
    return TRUE;
}
