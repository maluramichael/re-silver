# Holt den gemeinsamen Code aus dem Playbook nach common/ (HANDBUCH.md Abschnitt 27).
#   pwsh -File tools/sync-common.ps1 [-Playbook <ordner>]   kopieren, VERSION und MANIFEST schreiben
#   pwsh -File tools/sync-common.ps1 -Check                 common/ passt zum MANIFEST (ohne Playbook, auch auf GitHub)
# common/ ist eine eingebettete Kopie: nie im Projekt ändern. Fehlt etwas, die Änderung als Notiz in die .inbox des
# Playbooks legen. Vorlage: re-playbook/templates/tools/sync-common.ps1, unverändert übernehmen.
param([switch]$Check, [string]$Playbook = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$target = Join-Path $repo "common"
$manifest = Join-Path $target "MANIFEST"

function Get-ContentHash([string]$path) {
	# Zeilenenden vereinheitlichen, sonst ändert core.autocrlf die Prüfsumme.
	$bytes = [Text.Encoding]::UTF8.GetBytes(([IO.File]::ReadAllText($path) -replace "`r`n", "`n"))
	return [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLower()
}

if ($Check) {
	if (-not (Test-Path $manifest)) { throw "common/MANIFEST fehlt: pwsh -File tools/sync-common.ps1" }
	$want = @{}
	foreach ($line in Get-Content $manifest) { $hash, $rel = $line -split "  ", 2; $want[$rel] = $hash }
	$have = @(Get-ChildItem $target -Recurse -File | ForEach-Object { $_.FullName.Substring($target.Length + 1).Replace('\', '/') } | Where-Object { $_ -notin "MANIFEST", "VERSION" })
	$bad = @()
	foreach ($rel in $want.Keys) {
		$file = Join-Path $target $rel
		if (-not (Test-Path $file)) { $bad += "fehlt: common/$rel" }
		elseif ((Get-ContentHash $file) -ne $want[$rel]) { $bad += "im Projekt geändert: common/$rel" }
	}
	foreach ($rel in $have) { if (-not $want.ContainsKey($rel)) { $bad += "nicht aus dem Playbook: common/$rel" } }
	if ($bad) { $bad | Sort-Object | Write-Host; exit 1 }
	Write-Host "common/ passt zum Playbook-Stand $((Get-Content (Join-Path $target 'VERSION') -Raw).Trim())"
	exit 0
}

if (-not $Playbook) {
	# Nachbarordner des Hauptarbeitsbaums, auch aus einem Worktree heraus.
	$gitDir = git -C $repo rev-parse --path-format=absolute --git-common-dir
	$Playbook = Join-Path (Split-Path -Parent (Split-Path -Parent $gitDir)) "re-playbook"
}
if (-not (Test-Path (Join-Path $Playbook "common"))) { throw "Playbook nicht gefunden: $Playbook (-Playbook <ordner>)" }
if (git -C $Playbook status --porcelain -- common) { throw "common/ im Playbook hat uncommittete Änderungen" }
$files = @(git -C $Playbook ls-files -- common | Where-Object { $_ -notlike "common/tests/*" })
if (-not $files) { throw "keine Dateien unter common/ im Playbook" }
if (Test-Path $target) { Remove-Item $target -Recurse -Force }
$lines = foreach ($f in $files) {
	$rel = $f.Substring("common/".Length)
	$dst = Join-Path $target $rel
	New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
	Copy-Item (Join-Path $Playbook $f) $dst
	# Copy-Item behält den alten Zeitstempel. Ist der Header älter als die Objektdateien, baut MSBuild nicht neu und
	# alte Objekte passen nicht mehr zum Header (re-silver: ein Testfall wurde mit Datenmüll still übersprungen).
	(Get-Item $dst).LastWriteTime = Get-Date
	"$(Get-ContentHash $dst)  $rel"
}
$version = git -C $Playbook log -1 --format=%h -- common
[IO.File]::WriteAllText($manifest, (($lines -join "`n") + "`n"))
[IO.File]::WriteAllText((Join-Path $target "VERSION"), "$version`n")
Write-Host "common/ auf Playbook-Stand $version ($($files.Count) Dateien)"
