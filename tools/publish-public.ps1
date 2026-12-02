# Spiegelt den aktuellen Stand als bereinigte, eigene History in ein öffentliches Repo.
#   pwsh -File tools/publish-public.ps1 [-DryRun] [-Message "..."]
#
# Das private Repo behält seine volle History. Öffentlich gibt es je Aufruf genau einen Commit
# "Snapshot <datum>", dessen Baum der Baum von HEAD ist, abzüglich der Pfade aus tools/public/exclude.txt.
# Vorher sucht git grep im bereinigten Baum nach den Mustern aus tools/public/deny.txt (private Adressen,
# Rechnernamen, Pfade); jeder Treffer bricht ab. deny.txt selbst ist ausgeschlossen.
# Remote, Name und Mail für die öffentlichen Commits stehen in .local/machine.json:
#   "public_remote": "github", "public_name": "...", "public_email": "<id>+<login>@users.noreply.github.com"
param([switch]$DryRun, [string]$Message = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
$cfg = Get-MachineConfig $repo
Push-Location $repo
try {
	if (git status --porcelain --untracked-files=no) { throw "Arbeitsbaum nicht sauber: erst committen" }
	$lines = { param($f) Get-Content (Join-Path $PSScriptRoot "public/$f") | Where-Object { $_.Trim() -and -not $_.StartsWith("#") } }
	$exclude = & $lines "exclude.txt"
	$deny = & $lines "deny.txt"

	# Eigener Index, damit der echte Index unberührt bleibt.
	$index = Join-Path $repo ".local/public.index"
	$env:GIT_INDEX_FILE = $index
	try {
		git read-tree HEAD
		foreach ($e in $exclude) { git rm --cached -r -q --ignore-unmatch -- $e | Out-Null }
		$grepArgs = @("grep", "--cached", "-n", "-I", "-i", "-E")
		foreach ($d in $deny) { $grepArgs += @("-e", $d) }
		$hits = & git @grepArgs
		if ($hits) {
			$hits | Select-Object -First 40 | ForEach-Object { Write-Host "  $_" }
			throw "private Angaben im öffentlichen Baum ($(@($hits).Count) Treffer), nichts veröffentlicht"
		}
		$tree = (git write-tree).Trim()
		$files = @(git ls-files).Count
	}
	finally {
		Remove-Item Env:GIT_INDEX_FILE
		Remove-Item $index -ErrorAction SilentlyContinue
	}

	$remote = $cfg.public_remote
	git fetch -q $remote 2>$null
	$parent = (git rev-parse -q --verify "refs/remotes/$remote/master" 2>$null)
	if ($parent -and (git rev-parse "$parent^{tree}").Trim() -eq $tree) { Write-Host "öffentlicher Stand ist aktuell"; return }

	if (-not $Message) { $Message = "Snapshot $(Get-Date -Format 'yyyy-MM-dd')" }
	$env:GIT_AUTHOR_NAME = $cfg.public_name; $env:GIT_AUTHOR_EMAIL = $cfg.public_email
	$env:GIT_COMMITTER_NAME = $cfg.public_name; $env:GIT_COMMITTER_EMAIL = $cfg.public_email
	$commitArgs = @("commit-tree", $tree, "-m", $Message)
	if ($parent) { $commitArgs += @("-p", $parent.Trim()) }
	$commit = (& git @commitArgs).Trim()
	Write-Host "bereinigter Commit $commit mit $files Dateien (Baum $tree)"
	if ($DryRun) { Write-Host "Probelauf: nicht gepusht"; return }
	git push $remote "${commit}:refs/heads/master"
	if ($LASTEXITCODE -ne 0) { throw "Push nach $remote fehlgeschlagen" }
}
finally {
	foreach ($v in "GIT_AUTHOR_NAME", "GIT_AUTHOR_EMAIL", "GIT_COMMITTER_NAME", "GIT_COMMITTER_EMAIL") { Remove-Item "Env:$v" -ErrorAction SilentlyContinue }
	Pop-Location
}
