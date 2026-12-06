# Baut silver.exe, silver_test.exe und re-silver-setup.exe (Release, Win32, v141_xp) nach .local/bin und lässt den
# Test laufen. -Version setzt die Versionsnummer im Setup (Release, docs/installer.md), sonst gilt die zuletzt gesetzte.
# Ist re-silver per Setup installiert, ersetzt ein getesteter Build von master dort re-silver.exe und das Setup.
#   pwsh -File tools/build.ps1 [-NoTest] [-Game <spielverzeichnis>] [-Version 0.1.0]
# Braucht Visual Studio 2022 mit "MSVC v141 x86/x64 (14.16)" und "C++ Windows XP Support for VS 2017 (v141)".
# Spielverzeichnis: -Game, sonst "game_dir" aus .local/machine.json (installiertes Silver mit silver/ und fixed.pal).
param([switch]$NoTest, [string]$Game = "", [string]$Version = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$build = Join-Path $repo ".local/build"
$bin = Join-Path $repo ".local/bin"

& (Join-Path $PSScriptRoot "check-names.ps1")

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
foreach ($exe in "app/Release/silver.exe", "tests/Release/silver_test.exe", "setup/Release/re-silver-setup.exe", "launcher/Release/re-silver-launcher.exe") {
	Copy-Item (Join-Path $build $exe) $bin -Force
}
Write-Host "gebaut: $bin/silver.exe, $bin/silver_test.exe, $bin/re-silver-setup.exe, $bin/re-silver-launcher.exe"

if (-not $NoTest) {
	. (Join-Path $PSScriptRoot "machine.ps1")
	if (-not $Game) {
		$Game = (Get-MachineConfig $repo).game_dir
	}
	$env:SILVER_BACKGROUND = "1"  # Testfenster minimiert, ohne Fokus und Ton (platform/window.h)
	& (Join-Path $bin "silver_test.exe") $Game
	Remove-Item Env:SILVER_BACKGROUND
	if ($LASTEXITCODE -ne 0) { throw "silver_test fehlgeschlagen" }

	# Getesteter Build von master im Hauptarbeitsbaum ersetzt die installierte Fassung (Setup, docs/installer.md),
	# damit die Verknüpfung auf dem Desktop immer den neuesten Stand startet. Agenten-Worktrees und Zweige nicht.
	$key = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\re-silver"
	$dir = (Get-ItemProperty $key -ErrorAction SilentlyContinue).InstallLocation
	$main = [IO.Path]::GetFullPath((Get-MainWorktree $repo)) -eq [IO.Path]::GetFullPath($repo)
	if ($dir -and $main -and (git -C $repo branch --show-current) -eq "master") {
		try {
			Copy-Item (Join-Path $bin "silver.exe") (Join-Path $dir "re-silver.exe") -Force
			Copy-Item (Join-Path $bin "re-silver-setup.exe") $dir -Force
			Copy-Item (Join-Path $bin "re-silver-launcher.exe") $dir -Force
			Write-Host "installiert: $dir\re-silver.exe"
		} catch {
			Write-Warning "Installierte Fassung nicht ersetzt (läuft re-silver noch?): $($_.Exception.Message)"
		}
	}
}
