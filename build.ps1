# Builds the 32-bit dinput8.dll into .\build and the release zip into .\dist
# Needs Visual Studio 2019/2022 (or Build Tools) with the C++ x86/x64 tools.
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'MSVC C++ tools not found' }
$root = $PSScriptRoot
New-Item -ItemType Directory -Force "$root\build", "$root\dist" | Out-Null
$cmd = "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x86 >nul && cd /d `"$root\build`" && " +
       "cl /nologo /O2 /W3 /EHsc /MT /LD `"$root\src\slow_turn_fix.cpp`" /Fe:dinput8.dll " +
       "/link /DEF:`"$root\src\dinput8.def`""
cmd /c $cmd
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }

# release zip: the DLL plus a short text readme
$stage = "$root\build\release"
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory $stage | Out-Null
Copy-Item "$root\build\dinput8.dll" $stage
Copy-Item "$root\INSTALL.txt" $stage
Copy-Item "$root\LICENSE" "$stage\LICENSE.txt"
Compress-Archive -Path "$stage\*" -DestinationPath "$root\dist\EmpireSlowTurnFix.zip" -Force
Get-Item "$root\build\dinput8.dll", "$root\dist\EmpireSlowTurnFix.zip"
