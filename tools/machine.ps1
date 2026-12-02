# Rechnerangaben für die Werkzeuge (Spielverzeichnis, Testrechner mit Windows XP, Bilderordner, GitHub-Identität).
# Werden aus .local/machine.json gelesen (gitignored, liegt nur auf dem eigenen Rechner).
# Vorlage: tools/machine.example.json. Einbinden mit:  . (Join-Path $PSScriptRoot "machine.ps1")
function Get-MainWorktree([string]$Repo) {
	$common = (& git -C $Repo rev-parse --path-format=absolute --git-common-dir 2>$null)
	if ($common) { return Split-Path -Parent $common }
	return $Repo
}

function Get-MachineConfig([string]$Repo) {
	$file = Join-Path $Repo ".local/machine.json"
	# Worktrees haben kein eigenes .local: die Datei des Hauptarbeitsbaums nehmen.
	if (-not (Test-Path $file)) { $file = Join-Path (Get-MainWorktree $Repo) ".local/machine.json" }
	if (-not (Test-Path $file)) { throw "Rechnerangaben fehlen: tools/machine.example.json nach .local/machine.json kopieren und ausfüllen" }
	return Get-Content $file -Raw | ConvertFrom-Json
}
