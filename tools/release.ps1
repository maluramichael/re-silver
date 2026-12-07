# Release: setzt auf den aktuellen Stand von master das Tag v<version> und pusht es an beide Push-Adressen.
# Den Rest macht .github/workflows/build.yml: baut das Setup aus genau diesem Stand und legt das GitHub-Release an.
#   pwsh -File tools/release.ps1 -Version 0.3.0 [-DryRun]
# Vorlage: re-playbook/templates/tools/release.ps1 (HANDBUCH.md Abschnitt 13, nach re-silver tools/release.ps1).
# Release-Text: tools/release-notes.md (englisch), sonst erzeugt GitHub ihn aus den Commits.
# Erwartet origin mit zwei Push-Adressen, darunter GitHub (HANDBUCH.md Abschnitt 15).
param([Parameter(Mandatory)][string]$Version, [switch]$DryRun)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$tag = "v$Version"
Push-Location $repo
try {
	if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Version wie 0.3.0 angeben" }
	if (git status --porcelain --untracked-files=no) { throw "Arbeitsbaum nicht sauber: erst committen" }
	git fetch -q origin
	if ((git rev-parse HEAD) -ne (git rev-parse origin/master)) { throw "HEAD ist nicht origin/master: erst pushen bzw. pullen" }
	if (git tag -l $tag) { throw "Tag $tag gibt es schon" }

	$github = @(git remote get-url --push --all origin) | Where-Object { $_ -match 'github\.com[:/](.+?)(\.git)?$' } | Select-Object -First 1
	if (-not $github) { throw "origin hat keine GitHub-Push-Adresse (HANDBUCH.md Abschnitt 15)" }
	$null = $github -match 'github\.com[:/](.+?)(\.git)?$'
	$gh = $Matches[1]

	if ($DryRun) { Write-Host "Probelauf: würde $tag auf $(git rev-parse --short HEAD) setzen und nach origin pushen ($gh)"; return }
	git tag -a $tag -m "$(Split-Path -Leaf $repo) $Version"
	git push origin $tag
	if ($LASTEXITCODE -ne 0) { throw "Tag $tag nicht gepusht" }
	Write-Host "Tag $tag gepusht; GitHub baut jetzt das Setup und legt das Release an:"
	Write-Host "  gh run list -R $gh --workflow build.yml --limit 1"
	Write-Host "  https://github.com/$gh/releases/tag/$tag"
}
finally { Pop-Location }
