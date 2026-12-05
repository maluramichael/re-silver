# Release für Tester: baut das Setup mit Versionsnummer, lässt den Test laufen, veröffentlicht den Snapshot
# (tools/publish-public.ps1) und legt darauf das GitHub-Release v<version> mit re-silver-setup.exe an.
#   pwsh -File tools/release.ps1 -Version 0.2.0 [-Notes "- Own icon ..."] [-DryRun]
# -Notes kommt als "What's new" vor den festen Text aus tools/release-notes.md. -DryRun baut und prüft alles,
# veröffentlicht aber nichts. Braucht gh (angemeldet) und .local/machine.json (public_remote).
param([Parameter(Mandatory)][string]$Version, [string]$Notes = "", [switch]$DryRun)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
$cfg = Get-MachineConfig $repo
$tag = "v$Version"
Push-Location $repo
try {
	if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Version wie 0.2.0 angeben" }
	if (git status --porcelain --untracked-files=no) { throw "Arbeitsbaum nicht sauber: erst committen" }
	git fetch -q origin
	if ((git rev-parse HEAD) -ne (git rev-parse origin/master)) { throw "HEAD ist nicht origin/master: erst pushen bzw. pullen" }

	# owner/repo aus der URL des öffentlichen Remotes (git@github.com:owner/repo.git oder https://...)
	$url = (git remote get-url $cfg.public_remote).Trim()
	if ($url -notmatch 'github\.com[:/](.+?)(\.git)?$') { throw "kein GitHub-Remote: $url" }
	$gh = $Matches[1]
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
		& (Join-Path $PSScriptRoot "publish-public.ps1") -DryRun
		Write-Host "Probelauf: würde $tag auf $gh anlegen mit $setup"
		return
	}
	& (Join-Path $PSScriptRoot "publish-public.ps1") -Message "re-silver $Version"
	git fetch -q $cfg.public_remote
	$target = (git rev-parse "refs/remotes/$($cfg.public_remote)/master").Trim()
	gh release create $tag $setup -R $gh --target $target --title "re-silver $Version (test build)" --notes-file $body
	if ($LASTEXITCODE -ne 0) { throw "gh release create fehlgeschlagen" }
	gh release view $tag -R $gh --json url,assets --jq '.url, (.assets[] | .name + " " + (.size | tostring))'
}
finally { Pop-Location }
