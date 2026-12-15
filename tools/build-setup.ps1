# Baut Engine, Launcher und Setup mit Versionsnummer und lässt die Tests laufen, die ohne Spieldaten gehen.
# Derselbe Ablauf wie in .github/workflows/build.yml, damit lokal und auf GitHub dasselbe Setup entsteht.
#   pwsh -File tools/build-setup.ps1 [-Version 0.3.0] [-Full]
# Vorlage: re-playbook/templates/tools/build-setup.ps1 (HANDBUCH.md Abschnitt 13). Im Projekt nur den Block
# "Projekt" anpassen.
#
# Ohne -Version bleibt die zuletzt gesetzte Versionsnummer im CMake-Cache stehen (lokal praktisch); der Workflow
# gibt immer eine mit (Tag oder "dev-<commit>"). -Full lässt die Tests zusätzlich gegen die Spieldaten (game_dir aus .local/machine.json) laufen
# (nur lokal, auf GitHub gibt es keine).
# Tests ohne Spieldaten: das Testprogramm bekommt einen leeren Ordner. Fälle, die Spieldaten brauchen, melden
# sich als übersprungen (HANDBUCH.md Abschnitt 13, need_game_data), alle anderen müssen bestehen.
# Voraussetzung: tools/build.ps1 versteht -NoTest und -Version und braucht dafür weder .local/machine.json noch
# Spieldaten.
param([string]$Version = "", [switch]$Full)
$ErrorActionPreference = "Stop"

# Projekt
$Project = "re-silver"                  # Setup: .local/bin/re-silver-setup.exe
$TestExe = "silver_test.exe"            # Testprogramm in .local/bin
$BackgroundEnv = "SILVER_BACKGROUND"     # Hintergrundmodus (HANDBUCH.md Abschnitt 18)

$repo = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $repo ".local/bin"
if ($Version) { & (Join-Path $PSScriptRoot "build.ps1") -NoTest -Version $Version }
else { & (Join-Path $PSScriptRoot "build.ps1") -NoTest; $Version = "(Version aus dem CMake-Cache)" }
if ($LASTEXITCODE -and $LASTEXITCODE -ne 0) { throw "tools/build.ps1 fehlgeschlagen" }

$setup = Join-Path $bin "$Project-setup.exe"
if (-not (Test-Path $setup)) { throw "Setup fehlt: $setup" }

# Tests im Hintergrundmodus: kein Fenster im Vordergrund, kein Ton, keine MessageBox.
Set-Item "Env:$BackgroundEnv" "1"
$empty = Join-Path $repo ".local/no-game"
New-Item -ItemType Directory -Force $empty | Out-Null
& (Join-Path $bin $TestExe) $empty
if ($LASTEXITCODE -ne 0) { throw "$TestExe ohne Spieldaten fehlgeschlagen" }
if ($Full) {
	# re-silver: Spielverzeichnis aus .local/machine.json (game_dir) statt .local/game
	. (Join-Path $PSScriptRoot "machine.ps1")
	& (Join-Path $bin $TestExe) (Get-MachineConfig $repo).game_dir
	if ($LASTEXITCODE -ne 0) { throw "$TestExe mit Spieldaten fehlgeschlagen" }
}

# Portable Fassung: dieselben Exes wie im Setup als Zip zum Entpacken (Launcher, Steam Deck), ohne Registry und Startmenü.
$vtag = if ($Version -match '^\d') { $Version } else { "dev" }
$zip = Join-Path $bin "$Project-$vtag-portable.zip"
$stage = Join-Path $repo ".local/portable/$Project"
Remove-Item (Split-Path $stage) -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item (Join-Path $bin "silver.exe") (Join-Path $stage "re-silver.exe")
Copy-Item (Join-Path $bin "re-silver-launcher.exe") $stage
Copy-Item (Join-Path $repo "LICENSE") (Join-Path $stage "LICENSE.txt")
Copy-Item (Join-Path $repo "NOTICE") (Join-Path $stage "NOTICE.txt")
Copy-Item (Join-Path $repo "setup/portable-readme.txt") (Join-Path $stage "README.txt")
Remove-Item $zip -ErrorAction SilentlyContinue
Compress-Archive -Path $stage -DestinationPath $zip
Write-Host "Portable: $zip"

$hash = (Get-FileHash $setup -Algorithm SHA256).Hash.ToLower()
Write-Host "Setup $Version`: $setup"
Write-Host "SHA256 $hash"
