# Release für Tester: baut das Setup mit Versionsnummer, lässt den Test laufen und legt auf HEAD das GitHub-Release
# v<version> mit re-silver-setup.exe an. HEAD muss gepusht sein (origin pusht an server und GitHub).
#   pwsh -File tools/release.ps1 -Version 0.2.0 [-Notes "- Own icon ..."] [-DryRun]
# -Notes kommt als "What's new" vor den festen Text aus tools/release-notes.md. -DryRun baut und prüft alles,
# veröffentlicht aber nichts. Braucht gh (angemeldet).
param([Parameter(Mandatory)][string]$Version, [string]$Notes = "", [switch]$DryRun)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$tag = "v$Version"
Push-Location $repo
try {
	if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Version wie 0.2.0 angeben" }
	if (git status --porcelain --untracked-files=no) { throw "Arbeitsbaum nicht sauber: erst committen" }
	$head = (git rev-parse HEAD).Trim()

	# GitHub-Adresse aus den Push-Adressen von origin (git@github.com:owner/repo.git oder https://...)
	$url = git remote get-url --push --all origin | Where-Object { $_ -match 'github\.com' } | Select-Object -First 1
	if (-not $url -or $url -notmatch 'github\.com[:/](.+?)(\.git)?$') { throw "origin hat keine GitHub-Push-Adresse" }
	$gh = $Matches[1]
	$remoteHead = ((git ls-remote $url refs/heads/master) -split '\s+')[0]
	if ($remoteHead -ne $head) { throw "HEAD $head liegt nicht auf GitHub master ($remoteHead): erst git push" }
	gh release view $tag -R $gh *> $null
	if ($LASTEXITCODE -eq 0) { throw "Release $tag gibt es schon" }

	& (Join-Path $PSScriptRoot "build.ps1") -Version $Version
	$setup = Join-Path $repo ".local/bin/re-silver-setup.exe"

	$body = Join-Path $repo ".local/release-notes-$Version.md"
	$text = Get-Content (Join-Path $PSScriptRoot "release-notes.md") -Raw
	if ($Notes) { $text = "## What's new`n`n$Notes`n`n$text" }
	Set-Content $body $text -NoNewline
	Write-Host "Release-Text: $body"

	if ($DryRun) {
		Write-Host "Probelauf: würde $tag auf $gh an $head anlegen mit $setup"
		return
	}
	gh release create $tag $setup -R $gh --target $head --title "re-silver $Version (test build)" --notes-file $body
	if ($LASTEXITCODE -ne 0) { throw "gh release create fehlgeschlagen" }
	gh release view $tag -R $gh --json url,assets --jq '.url, (.assets[] | .name + " " + (.size | tostring))'
}
finally { Pop-Location }
