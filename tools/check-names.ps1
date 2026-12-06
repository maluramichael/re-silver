# Bricht ab, wenn zwei Header unter engine/ denselben Typnamen auf oberster Ebene definieren.
#   pwsh -File tools/check-names.ps1
# Vorlage: re-playbook/templates/tools/check-names.ps1 (aus re-sacredgold). Läuft als erster Schritt von tools/build.ps1.
# Hintergrund: Alle Module liegen im selben Namespace. Zwei verschiedene Klassen gleichen Namens verletzen die
# One-Definition-Rule, der Linker meldet das bei Klassen und Inline-Funktionen nicht und nimmt still eine der beiden
# (re-sacredgold: RasterVertex in engine/model und engine/world, Absturz in der Heldenwahl, behoben in d272186).
# Geprüft werden Definitionen in Spalte 0 von Headern (struct/class/enum/union Name { oder :). Verschachtelte Typen
# (eingerückt) und Typen in .cpp-Dateien (anonyme Namensräume) sind ausgenommen.
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$pattern = '^(?:struct|class|union|enum(?:\s+class)?)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?:final\s*)?[:{]'
$seen = @{}
Get-ChildItem (Join-Path $repo "engine") -Recurse -Filter *.h | ForEach-Object {
	$rel = $_.FullName.Substring($repo.Length + 1).Replace('\', '/')
	# Namensraum: Stapel aus "namespace a::b {" in Spalte 0, geschlossen von "}  // namespace ..." (Schreibweise aller
	# clang-format). Nur der zuletzt geöffnete reichte nicht: nach "namespace music { ... }" galt der Rest der Datei
	# als music::, und eine doppelte struct dahinter fiel nicht auf (re-gruntz 0b59473). Wer Namensräume ohne diesen
	# Kommentar schließt, muss die Regel anpassen.
	$stack = New-Object System.Collections.Generic.List[string]
	foreach ($line in Get-Content $_.FullName) {
		if ($line -match '^namespace\s+([A-Za-z_][A-Za-z0-9_:]*)\s*\{') { $stack.Add($Matches[1]); continue }
		if ($line -match '^\}\s*//\s*namespace' -and $stack.Count) { $stack.RemoveAt($stack.Count - 1); continue }
		if ($line -match $pattern) {
			$ns = $stack -join "::"
			$name = if ($ns) { "${ns}::$($Matches[1])" } else { $Matches[1] }
			if (-not $seen.ContainsKey($name)) { $seen[$name] = New-Object System.Collections.Generic.List[string] }
			if (-not $seen[$name].Contains($rel)) { $seen[$name].Add($rel) }
		}
	}
}
$dups = $seen.GetEnumerator() | Where-Object { $_.Value.Count -gt 1 } | Sort-Object Name
if ($dups) {
	foreach ($d in $dups) { Write-Host "  $($d.Name): $($d.Value -join ', ')" }
	throw "gleiche Typnamen in mehreren Headern (ODR-Gefahr), bitte umbenennen"
}
Write-Host "Typnamen eindeutig ($($seen.Count) Typen in Headern)"
