# Wandelt die 4 AVI-Filme von Silver (silver/intro/intro.avi, info.avi, out2.avi, outcomp.avi; Bild in Intel
# Indeo 3.2) einmalig in eine Fassung, die re-silver selbst dekodiert: AVI mit Motion-JPEG (ein Baseline-JPEG je
# Bild, engine/video/jpeg.h) und dem Originalton unverändert kopiert (IMA ADPCM). Die Originale bleiben, wie sie
# sind. Braucht ein selbst installiertes ffmpeg mit Indeo-3-Dekoder und MJPEG-Encoder (geprüft mit 7.1.1).
# Hintergrund und Wahl des Formats: docs/module-video.md, Abschnitt "Gewandelte Filme".
#
#   pwsh -File tools/convert-videos.ps1 [-Game <spiel>] [-Ffmpeg <ffmpeg.exe>] [-Target <ordner>] [-Quality 3] [-Force]
#
# -Game     Spielverzeichnis (Ordner mit silver/), sonst "game_dir" aus .local/machine.json
# -Ffmpeg   ffmpeg.exe, sonst "ffmpeg" aus .local/machine.json, sonst ffmpeg im PATH
# -Target   Zielordner, sonst "video_dir" aus .local/machine.json, sonst <spiel>/silver/intro/re-silver
#           (dort sucht silver.exe ohne weitere Angabe; ein anderer Ordner braucht silver.exe -video-dir <ordner>)
# -Quality  MJPEG-Quantisierer 2 (besser, größer) bis 31; 3 ergibt am Intro im Mittel 38 dB PSNR zum Original
# -Force    auch fertige Dateien neu wandeln
# -fps_mode cfr: the Russian intro.avi has one broken Indeo frame; ffmpeg drops it, cfr repeats the previous one so the
# frame count still matches the original. The sound is IMA ADPCM, or MS ADPCM in the English and Russian intro.avi.
# Fertige Dateien werden übersprungen, wenn ihre Prüfung besteht (Bildzahl, Maße, Codec, Tonblöcke wie im Original).
# Windows PowerShell 5.1 bricht unter "Stop" bei der ersten Fehlerzeile eines Programms ab, sobald die Fehlerausgabe
# umgeleitet ist (2>&1, *>, ISE): Funktionen, die ffmpeg oder ffprobe starten, stellen deshalb auf "Continue".
# Meldungen englisch (Tester), nur ASCII: PowerShell 5.1 liest die Datei ohne BOM nicht als UTF-8.
param([string]$Game = "", [string]$Ffmpeg = "", [string]$Target = "", [ValidateRange(2, 31)][int]$Quality = 3,
	[switch]$Force)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot

$cfg = $null
try {
	. (Join-Path $PSScriptRoot "machine.ps1")
	$cfg = Get-MachineConfig $repo
} catch {
	$cfg = $null  # ohne .local/machine.json gehen alle Angaben als Parameter
}
function Get-CfgValue([string]$Name) {
	if ($cfg -and ($cfg.PSObject.Properties.Name -contains $Name)) { return [string]$cfg.$Name }
	return ""
}

if (-not $Game) { $Game = Get-CfgValue "game_dir" }
if (-not $Game) { throw "Game folder missing: -Game <folder that contains silver>" }
$Game = $Game -replace '\\', '/'
if ((Split-Path -Leaf $Game) -ieq "silver" -and -not (Test-Path (Join-Path $Game "silver/intro"))) { $Game = Split-Path -Parent $Game }
$intro = Join-Path $Game "silver/intro"
if (-not (Test-Path $intro)) { throw "No folder silver/intro in $Game" }

if (-not $Target) { $Target = Get-CfgValue "video_dir" }
if (-not $Target) { $Target = Join-Path $intro "re-silver" }
New-Item -ItemType Directory -Force $Target | Out-Null

if (-not $Ffmpeg) { $Ffmpeg = Get-CfgValue "ffmpeg" }
if (-not $Ffmpeg) {
	$cmd = Get-Command ffmpeg -ErrorAction SilentlyContinue
	if (-not $cmd) { throw "ffmpeg not found: install it (https://ffmpeg.org) or pass -Ffmpeg <path to ffmpeg.exe>" }
	$Ffmpeg = $cmd.Source
}
if (-not (Test-Path $Ffmpeg)) { throw "ffmpeg not found: $Ffmpeg" }
$ffprobe = Join-Path (Split-Path -Parent $Ffmpeg) "ffprobe.exe"
if (-not (Test-Path $ffprobe)) {
	$cmd = Get-Command ffprobe -ErrorAction SilentlyContinue
	$ffprobe = if ($cmd) { $cmd.Source } else { "" }
}

$version = (& $Ffmpeg -hide_banner -version | Select-Object -First 1)
Write-Host "ffmpeg: $Ffmpeg ($version)"
if (-not ((& $Ffmpeg -hide_banner -h decoder=indeo3 2>&1 | Out-String) -match "Decoder indeo3")) {
	throw "This ffmpeg has no Indeo 3 decoder, use a full build from https://ffmpeg.org"
}
if (-not ((& $Ffmpeg -hide_banner -h encoder=mjpeg 2>&1 | Out-String) -match "Encoder mjpeg")) {
	throw "This ffmpeg has no MJPEG encoder, use a full build from https://ffmpeg.org"
}

# Ströme einer Datei über ffprobe: Codec, Maße, gezählte Pakete (Bilder bzw. Tonblöcke).
function Get-StreamInfo([string]$File, [string]$Select) {
	$ErrorActionPreference = "Continue"
	$out = & $ffprobe -v error -select_streams $Select -count_packets `
		-show_entries "stream=codec_name,width,height,nb_read_packets" -of "default=noprint_wrappers=1" $File
	if ($LASTEXITCODE -ne 0) { return $null }
	$h = @{}
	foreach ($line in $out) { if ($line -match "^([a-z_]+)=(.*)$") { $h[$Matches[1]] = $Matches[2] } }
	return $h
}

# Prüft eine gewandelte Datei gegen ihr Original. Liefert $null, wenn alles passt, sonst den Grund.
function Test-Converted([string]$Dst, [string]$Src) {
	if (-not (Test-Path $Dst)) { return "missing" }
	$fs = [System.IO.File]::OpenRead($Dst)
	try {
		$head = New-Object byte[] 4096
		$n = $fs.Read($head, 0, $head.Length)
	} finally { $fs.Close() }
	$text = [System.Text.Encoding]::ASCII.GetString($head, 0, $n)
	if (-not $text.StartsWith("RIFF") -or $text.Substring(8, 4) -ne "AVI ") { return "not an AVI file" }
	if (-not $text.Contains("MJPG")) { return "no MJPG in the header" }
	if ($ffprobe) {
		$sv = Get-StreamInfo $Src "v:0"
		$dv = Get-StreamInfo $Dst "v:0"
		if (-not $dv) { return "ffprobe cannot read the file" }
		if ($dv.codec_name -ne "mjpeg") { return "video codec is $($dv.codec_name)" }
		if ($dv.width -ne $sv.width -or $dv.height -ne $sv.height) { return "size $($dv.width)x$($dv.height) instead of $($sv.width)x$($sv.height)" }
		if ($dv.nb_read_packets -ne $sv.nb_read_packets) { return "$($dv.nb_read_packets) frames instead of $($sv.nb_read_packets)" }
		$sa = Get-StreamInfo $Src "a:0"
		$da = Get-StreamInfo $Dst "a:0"
		if ($sa -and $sa.codec_name) {
			if (-not $da -or $da.codec_name -ne $sa.codec_name) { return "sound is missing or was not copied" }
			if ($da.nb_read_packets -ne $sa.nb_read_packets) { return "$($da.nb_read_packets) sound blocks instead of $($sa.nb_read_packets)" }
		}
	} else {
		# Ohne ffprobe: einmal ganz dekodieren lassen, Fehler zählen.
		$ErrorActionPreference = "Continue"
		$err = & $Ffmpeg -v error -nostdin -i $Dst -f null - 2>&1 | ForEach-Object { "$_" } | Out-String
		if ($LASTEXITCODE -ne 0 -or $err.Trim()) { return "ffmpeg reports errors: $($err.Trim())" }
	}
	return $null
}

# Wandelt eine Datei und liefert die Zeilen, die ffmpeg dabei als Fehler meldet. Rückgabewert in $LASTEXITCODE.
function Convert-Movie([string]$Src, [string]$Dst) {
	$ErrorActionPreference = "Continue"
	& $Ffmpeg -hide_banner -loglevel error -nostdin -y -i $Src -map 0:v:0 -map "0:a:0?" `
		-c:v mjpeg -pix_fmt yuvj420p -q:v $Quality -c:a copy -fps_mode cfr -f avi $Dst 2>&1 |
		ForEach-Object { "$_" } | Where-Object { $_ -and $_ -ne "System.Management.Automation.RemoteException" }
}

# Die zwei Meldungen zum kaputten Indeo-Bild im russischen intro.avi.
$knownFrame = "RLE code \w+ is not allowed|Error submitting packet to decoder"

$names = "intro", "info", "out2", "outcomp"
$failed = 0
foreach ($name in $names) {
	$src = Join-Path $intro "$name.avi"
	$dst = Join-Path $Target "$name.avi"
	if (-not (Test-Path $src)) { Write-Warning "$src is missing, skipped"; continue }
	if (-not $Force -and (Test-Path $dst)) {
		$why = Test-Converted $dst $src
		if (-not $why) { Write-Host "$name.avi: already converted, skipped"; continue }
		Write-Host "$name.avi: existing copy is unusable ($why), converting again"
	}
	$tmp = "$dst.part"
	Write-Host "$name.avi: converting to $dst (MJPEG q $Quality, sound copied) ..."
	$watch = [System.Diagnostics.Stopwatch]::StartNew()
	$lines = @(Convert-Movie $src $tmp)
	$code = $LASTEXITCODE
	$broken = @($lines | Where-Object { $_ -match "Error submitting packet to decoder" }).Count
	$known = $lines.Count -gt 0 -and $broken -le 1 -and -not ($lines | Where-Object { $_ -notmatch $knownFrame })
	# Ein Fehlercode allein wegen des einen bekannten Bildes zählt nicht, wenn ffprobe die Datei als vollständig belegt.
	if ($code -eq 0 -or ($known -and $ffprobe)) { $why = Test-Converted $tmp $src } else { $why = "ffmpeg exit code $code" }
	if ($why) {
		Remove-Item -Force -ErrorAction SilentlyContinue $tmp
		Write-Warning "$name.avi: not converted: $why"
		$lines | ForEach-Object { Write-Host "  ffmpeg: $_" }
		$failed++
		continue
	}
	if ($known) {
		Write-Host "$name.avi: one picture of the original is broken (Indeo 3), the picture before it is shown instead. This is expected."
	} else {
		$lines | ForEach-Object { Write-Host "  ffmpeg: $_" }
	}
	Move-Item -Force $tmp $dst
	$mb = (Get-Item $dst).Length / 1MB
	Write-Host ("{0}.avi: done, {1:N1} MB, {2:N0} s" -f $name, $mb, $watch.Elapsed.TotalSeconds)
}
if ($failed) { throw "$failed movie(s) not converted, see the reason above" }
Write-Host "Output folder: $Target"
