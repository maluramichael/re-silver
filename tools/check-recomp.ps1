# Prüft .recomp.json für recomp.fyi (HANDBUCH.md Abschnitt 15). Läuft aus tools/check.ps1 (Schritt format) oder allein:
#   pwsh -File tools/check-recomp.ps1
# Regeln nach https://recomp.fyi/add und https://recomp.fyi/schema/v1.json (gelesen am 07.12.2026). Das Board verwirft
# Unbrauchbares still, deshalb prüft das hier. Vorlage: re-playbook/templates/tools/check-recomp.ps1, unverändert.
param([string]$Path = "")
$ErrorActionPreference = "Stop"
if (-not $Path) { $Path = Join-Path (Split-Path -Parent $PSScriptRoot) ".recomp.json" }
$bad = @()
if (-not (Test-Path $Path)) { Write-Host ".recomp.json fehlt im Wurzelverzeichnis (Vorlage re-playbook/templates/.recomp.json)"; exit 1 }
$text = Get-Content $Path -Raw -Encoding utf8
if ((Get-Item $Path).Length -ge 8192) { $bad += "größer als 8 KB" }
# Ein ROM, ein ISO oder eine Bezugsquelle zu nennen, lässt das Board die ganze Datei ablehnen.
if ($text -match '(?i)\b(roms?|isos?)\b') { $bad += "erwähnt '$($Matches[0])': nie ROM, ISO oder Bezugsquellen" }
if ($text -match '<[A-Za-z][^>"]*>|SPIEL') { $bad += "Platzhalter nicht ersetzt: $($Matches[0])" }
try { $j = $text | ConvertFrom-Json -AsHashtable } catch { Write-Host ".recomp.json ist kein gültiges JSON: $($_.Exception.Message)"; exit 1 }

$allowed = '$schema', 'game', 'wikidata', 'system', 'type', 'original', 'project', 'status', 'targets', 'toolchain', 'approach', 'started', 'maintainers', 'links', 'mirrors', 'launchers', 'moved', 'previously', 'help', 'tags', 'notes'
foreach ($k in $j.Keys) { if ($allowed -notcontains $k -and $k -notlike 'x-*') { $bad += "unbekanntes Feld '$k' (version, builds, lastCommit liest das Board selbst)" } }
if (-not $j.moved) {
	foreach ($k in 'game', 'system', 'type', 'status') { if (-not $j[$k]) { $bad += "Feld '$k' fehlt" } }
}
foreach ($t in @($j.type)) { if ($t -and @('recomp', 'port', 'decomp') -cnotcontains $t) { $bad += "type '$t' unbekannt (unsere Nachbauten: port)" } }
$states = 'exploring', 'in-progress', 'playable', 'released', 'complete', 'paused', 'unknown'
if ($j.status -and $states -cnotcontains $j.status) { $bad += "status '$($j.status)' unbekannt ($($states -join ', '))" }
if ($j.wikidata -and $j.wikidata -cnotmatch '^Q[1-9][0-9]*$') { $bad += "wikidata muss Q und eine Zahl sein" }
foreach ($m in @($j.maintainers | Where-Object { $_ })) {
	if (-not $m.name) { $bad += "maintainers: name fehlt" }
	foreach ($k in $m.Keys) { if ($k -notin 'name', 'link') { $bad += "maintainers: Feld '$k' gibt es nicht (link, nicht url)" } }
}
foreach ($o in @($j.original | Where-Object { $_ })) {
	foreach ($k in $o.Keys) { if ($k -notin 'region', 'revision', 'serial', 'sha1') { $bad += "original: Feld '$k' gibt es nicht" } }
	if ($o.sha1 -and $o.sha1 -notmatch '^[0-9a-fA-F]{40}$') { $bad += "original.sha1 ist kein SHA1" }
}
$limits = @{ game = 120; project = 120; approach = 200; notes = 600 }
foreach ($k in $limits.Keys) { if ("$($j[$k])".Length -gt $limits[$k]) { $bad += "$k länger als $($limits[$k]) Zeichen (wird abgeschnitten)" } }

if ($bad) { Write-Host ".recomp.json:"; $bad | ForEach-Object { Write-Host "  $_" }; exit 1 }
Write-Host ".recomp.json passt (status $($j.status))"
