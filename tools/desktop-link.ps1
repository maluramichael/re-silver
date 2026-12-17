# Legt die Verknüpfung "re-silver (dev)" an, die den neuesten lokalen Build aus .local/bin startet.
#   pwsh -File tools/desktop-link.ps1 [-Dir <ordner>]      Vorgabe: Desktop
# Nach re-playbook/templates/tools/desktop-link.ps1. Ziel ist der Launcher: er nimmt kein -data, sondern merkt
# sich den Spielordner selbst (launcher.ini neben der Exe). tools/build.ps1 überschreibt die Exe bei jedem Build.
param([string]$Dir = [Environment]::GetFolderPath('Desktop'))
$ErrorActionPreference = 'Stop'
$bin = Join-Path (Split-Path -Parent $PSScriptRoot) '.local\bin'
$target = Join-Path $bin 're-silver-launcher.exe'
if (-not (Test-Path $target)) { throw "keine Exe in ${bin}: erst pwsh -File tools/build.ps1" }
$link = Join-Path (Resolve-Path $Dir) 're-silver (dev).lnk'
$sc = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
$sc.TargetPath = $target
$sc.WorkingDirectory = $bin
$sc.IconLocation = "$target,0"
$sc.Description = 're-silver: newest local build'
$sc.Save()
Write-Host "Verknüpfung: $link -> $target"
