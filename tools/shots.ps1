# Nimmt die README-Galerie neu auf (re-playbook Abschnitt 21, Vorlage templates/tools/shots.ps1).
#   pwsh -File tools/shots.ps1 [-Only name1,name2]   aufnehmen: braucht .local/bin (tools/build.ps1 mit Tests, dabei
#                                                    entstehen die Spielstände in .local/playthrough) und Spieldaten
#   pwsh -File tools/shots.ps1 -Check                nur prüfen: README-Galerie passt zu shots.txt, alle Bilder da
# Liste: docs/images/shots.txt. Bilder: docs/images/<name>.jpg, 1024 breit, das Rohbild bleibt als Beleg unter
# ~/.claude/screenshots/re-silver/galerie/.
param([string[]]$Only = @(), [switch]$Check)
$ErrorActionPreference = "Stop"
$Only = @($Only -split ",")  # pwsh -File reicht "a,b" als eine Zeichenkette
$repo = Split-Path -Parent $PSScriptRoot
$images = Join-Path $repo "docs/images"
$shots = Get-Content (Join-Path $images "shots.txt") -Encoding utf8 |
	Where-Object { $_.Trim() -and -not $_.StartsWith("#") } | ForEach-Object {
		$name, $caption, $argLine = $_ -split "\|", 3 | ForEach-Object { $_.Trim() }
		[pscustomobject]@{ Name = $name; Caption = $caption; Args = @(-split $argLine) }
	}

$rows = @("| | |", "|---|---|")
for ($i = 0; $i -lt $shots.Count; $i += 2) {
	$cells = @($shots[$i..([Math]::Min($i + 1, $shots.Count - 1))] |
		ForEach-Object { "![$($_.Caption)](docs/images/$($_.Name).jpg)<br>$($_.Caption)" })
	if ($cells.Count -eq 1) { $cells += "" }
	$rows += "| $($cells -join ' | ') |"
}
$readmePath = Join-Path $repo "README.md"
$readme = (Get-Content $readmePath -Raw -Encoding utf8) -replace "`r`n", "`n"
if ($readme -notmatch "<!-- gallery:start -->") { throw "README.md ohne <!-- gallery:start -->" }
$block = "<!-- gallery:start -->`n$($rows -join "`n")`n<!-- gallery:end -->"
$updated = [regex]::Replace($readme, "(?s)<!-- gallery:start -->.*?<!-- gallery:end -->", { param($m) $block })

if ($Check) {
	$missing = @($shots | Where-Object { -not (Test-Path (Join-Path $images "$($_.Name).jpg")) } | ForEach-Object Name)
	if ($missing.Count) { Write-Host "Bilder fehlen: $($missing -join ', ')" }
	if ($updated -ne $readme) { Write-Host "Galerie im README passt nicht zu shots.txt: pwsh -File tools/shots.ps1" }
	if ($missing.Count -or $updated -ne $readme) { exit 1 }
	Write-Host "Galerie passt ($($shots.Count) Bilder)"
	exit 0
}

. (Join-Path $PSScriptRoot "machine.ps1")
$game = (Get-MachineConfig $repo).game_dir
$bin = Join-Path $repo ".local/bin"
$tmp = (New-Item -ItemType Directory -Force (Join-Path $repo ".local/shots")).FullName
$keep = Join-Path $HOME ".claude/screenshots/re-silver/galerie/$(Get-Date -Format 'yyyyMMdd-HHmmss')"
New-Item -ItemType Directory -Force $keep | Out-Null
Add-Type -AssemblyName System.Drawing
$jpeg = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
$quality = [System.Drawing.Imaging.EncoderParameters]::new(1)
$quality.Param[0] = [System.Drawing.Imaging.EncoderParameter]::new([System.Drawing.Imaging.Encoder]::Quality, [long]88)

$failed = @()
foreach ($s in $shots) {
	if ($Only[0] -and $Only -notcontains $s.Name) { continue }
	$bmp = Join-Path $tmp "$($s.Name).bmp"
	Remove-Item $bmp -ErrorAction SilentlyContinue
	$argv = @($s.Args | ForEach-Object {
		$_.Replace("{out}", $bmp).Replace("{game}", $game).Replace("{saves}", "$repo/.local/playthrough").Replace("{ini}", "$images/shots.ini")
	})
	$exe = Join-Path $bin "silver.exe"
	if ($argv[0] -eq "launcher") {
		$exe = Join-Path $bin "re-silver-launcher.exe"
		$argv = @("-background") + @($argv | Select-Object -Skip 1)
	} else {
		$argv = @("-data", $game) + $argv
	}
	& uv run --no-project python -I (Join-Path $PSScriptRoot "hidden.py") --timeout 90 $exe @argv
	if (-not (Test-Path $bmp)) { Write-Host "$($s.Name): kein Bild (Exit $LASTEXITCODE)"; $failed += $s.Name; continue }
	$src = [System.Drawing.Image]::FromFile($bmp)
	$width = [Math]::Min(1024, $src.Width)  # das Launcherfenster ist schmaler
	$dst = [System.Drawing.Bitmap]::new($width, [int][Math]::Round($src.Height * $width / $src.Width))
	$g = [System.Drawing.Graphics]::FromImage($dst)
	$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
	$g.DrawImage($src, 0, 0, $dst.Width, $dst.Height)
	$g.Dispose(); $src.Dispose()
	$dst.Save((Join-Path $images "$($s.Name).jpg"), $jpeg, $quality)
	$dst.Dispose()
	Move-Item $bmp $keep -Force
	Write-Host "$($s.Name): docs/images/$($s.Name).jpg"
}
[System.IO.File]::WriteAllText($readmePath, $updated, [System.Text.UTF8Encoding]::new($false))
if ($failed.Count) { throw "ohne Bild: $($failed -join ', ')" }
