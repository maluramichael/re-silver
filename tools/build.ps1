# Baut silver.exe, silver_test.exe und re-silver-setup.exe (Release, Win32, v141_xp) nach .local/bin und lässt den
# Test laufen. -Version setzt die Versionsnummer im Setup (Release, docs/installer.md), sonst gilt die zuletzt gesetzte.
#   pwsh -File tools/build.ps1 [-NoTest] [-Game <spielverzeichnis>] [-Version 0.1.0]
# Braucht Visual Studio 2022 mit "MSVC v141 x86/x64 (14.16)" und "C++ Windows XP Support for VS 2017 (v141)".
# Spielverzeichnis: -Game, sonst "game_dir" aus .local/machine.json (installiertes Silver mit silver/ und fixed.pal).
param([switch]$NoTest, [string]$Game = "", [string]$Version = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$build = Join-Path $repo ".local/build"
$bin = Join-Path $repo ".local/bin"

if (-not (Test-Path (Join-Path $build "CMakeCache.txt"))) {
	cmake -S $repo -B $build -G "Visual Studio 17 2022" -A Win32 -T v141_xp
	if ($LASTEXITCODE -ne 0) { throw "CMake-Konfiguration fehlgeschlagen" }
}
if ($Version) {
	cmake -S $repo -B $build "-DSILVER_VERSION=$Version" | Out-Null
	if ($LASTEXITCODE -ne 0) { throw "CMake-Konfiguration fehlgeschlagen" }
}
cmake --build $build --config Release -- /nologo /v:minimal /p:XPDeprecationWarning=false
if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }

New-Item -ItemType Directory -Force $bin | Out-Null
foreach ($exe in "app/Release/silver.exe", "tests/Release/silver_test.exe", "setup/Release/re-silver-setup.exe") {
	Copy-Item (Join-Path $build $exe) $bin -Force
}
Write-Host "gebaut: $bin/silver.exe, $bin/silver_test.exe, $bin/re-silver-setup.exe"

if (-not $NoTest) {
	if (-not $Game) {
		. (Join-Path $PSScriptRoot "machine.ps1")
		$Game = (Get-MachineConfig $repo).game_dir
	}
	& (Join-Path $bin "silver_test.exe") $Game
	if ($LASTEXITCODE -ne 0) { throw "silver_test fehlgeschlagen" }
}
