# Slow turn fix for Empire: Total War

An unofficial fix for AI turns that get slower and slower in long sessions of **Empire: Total War 1.5.0.0** (the
current Steam version), up to minutes in which the game looks frozen. It only touches game code, not game data.

## The problem

The game keeps short texts, such as the internal names of interface parts, in one block of memory. When the block
is full, the game tidies it, which means walking through every entry. It makes the block bigger only if tidying
freed *nothing at all*.

Names of rebuilt interface parts (city labels, for example) pile up in the block turn after turn. In a test
campaign there were about 8 million entries after 57 turns. Once the block is nearly full, tidying frees a few
bytes, they are used up at once, and the game tidies again for almost every new text. Restarting the game empties
the block, which is why a reloaded save runs at normal speed again.

## The fix

If the block is still more than three quarters full after tidying, the fix doubles it right away, the same way the
game does it. Nothing else changes.

Measured in one modded campaign, 60 turns each, played by the AI:

| | Without | With |
|---|---|---|
| Time spent tidying, all turns | 639 s | 68 s |
| Longest AI phase | 332 s | 133 s |
| Average AI phase | 98 s | 88 s |

These runs used the same change built into a test tool. This DLL itself has only had short test runs.

The names still pile up, so the game slowly uses more memory the longer it runs. Restarting it now and then is
still a good idea. AI turns that are slow for other reasons don't get faster.

## What a proxy DLL is, and why you should be careful

Empire.exe loads a Windows library called `dinput8.dll` (DirectInput, used for keyboard input) when it
starts. Windows looks for that file in the game's own folder first, and only then in the Windows system
folder. A **proxy DLL** uses this: a file named `dinput8.dll` placed next to `Empire.exe` is loaded instead
of the real one. It passes every DirectInput call on to the real `dinput8.dll` in Windows, so input works
as normal. Because it runs inside the game process, it can also change the game's code in memory while the
game runs. That's how this fix works: the game files on disk are never modified, and deleting the DLL undoes
everything.

The same power is the danger. **A proxy DLL is a normal program with all the rights of your Windows user
account.** A malicious `dinput8.dll` could read or delete your files, steal saved logins, or install other
malware, and the game would still start normally. So:

- Only use a proxy DLL from a source you trust, and get this one only from this repository's Releases page,
  not from re-uploads elsewhere.
- Check that the file matches: the SHA-256 checksum of `dinput8.dll` is listed with each release. In
  PowerShell: `Get-FileHash dinput8.dll`.
- Or don't trust the download at all: read [`src/slow_turn_fix.cpp`](src/slow_turn_fix.cpp) (about 150 lines)
  and build the DLL yourself (see *Building*).
- Antivirus programs sometimes flag proxy DLLs because malware uses the same technique. That warning is
  about the technique, not proof either way. Don't simply turn off your antivirus for a file you haven't
  verified.
- Only one `dinput8.dll` can be in the game folder. If another mod already uses one, installing this
  replaces it.

## Install

1. Download `EmpireSlowTurnFix.zip` from the [Releases](../../releases) page.
2. Copy `dinput8.dll` into the game folder, next to `Empire.exe`.
   (Steam: right-click *Empire: Total War* → *Manage* → *Browse local files*.)
3. Play as usual. To check that it works, look for `empire_slow_turn_fix.log` next to `Empire.exe`. It should say
   `fix active`, and every time the block grows to 1 MB or more is recorded there.

**Uninstall:** delete `dinput8.dll` and `empire_slow_turn_fix.log` from the game folder.

## Compatibility

- Only for `Empire.exe` 1.5.0.0. The DLL checks the exact code before patching. On any other version it
  changes nothing and says so in the log.
- Works with Steam's original `Empire.exe`, which Windows can load at changing addresses, and with exes that a map mod has
  patched. Versions before 1.1 switched themselves off when the game wasn't loaded at `0x400000`.
- Works together with Empire Improvement Project (EIP, tested with 0.9.11-beta).
- Saves are not affected.
- It can't be combined with another mod that also ships a `dinput8.dll`. That includes
  [EmpireElectionFix](https://github.com/drexack/EmpireElectionFix) and
  [EmpireUnitControl](https://github.com/drexack/EmpireUnitControl).

## How it works

The DLL redirects one call, at `0x004B8A28` in the game's string allocator `0x004B8A00`, to a function that runs the
game's own tidy routine `0x004B9F70` and then enlarges the block if needed. All addresses are for the 32-bit
`Empire.exe` 1.5.0.0 with image base `0x400000`; the DLL
adds the distance if Windows loaded the game elsewhere. See [`src/slow_turn_fix.cpp`](src/slow_turn_fix.cpp).

## Building

You need Visual Studio 2019/2022 or the Build Tools, with the C++ workload. Run:

```powershell
powershell -File build.ps1
```

This produces `build\dinput8.dll` and `dist\EmpireSlowTurnFix.zip`.

## License

[MIT](LICENSE).

## Disclaimer

This is a fan-made fix. It is not affiliated with or endorsed by Creative Assembly or SEGA. *Empire: Total
War* is a trademark of its owners. Use at your own risk, and keep a backup of your saves.
