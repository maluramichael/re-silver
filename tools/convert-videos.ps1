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
if (-not $Game) { throw "Spielverzeichnis fehlt: -Game <ordner mit silver/>" }
$Game = $Game -replace '\\', '/'
if ((Split-Path -Leaf $Game) -ieq "silver" -and -not (Test-Path (Join-Path $Game "silver/intro"))) { $Game = Split-Path -Parent $Game }
$intro = Join-Path $Game "silver/intro"
if (-not (Test-Path $intro)) { throw "Kein Ordner silver/intro unter $Game" }

if (-not $Target) { $Target = Get-CfgValue "video_dir" }
if (-not $Target) { $Target = Join-Path $intro "re-silver" }
New-Item -ItemType Directory -Force $Target | Out-Null

if (-not $Ffmpeg) { $Ffmpeg = Get-CfgValue "ffmpeg" }
if (-not $Ffmpeg) {
	$cmd = Get-Command ffmpeg -ErrorAction SilentlyContinue
	if (-not $cmd) { throw "ffmpeg nicht gefunden: installieren (https://ffmpeg.org) oder -Ffmpeg <pfad zu ffmpeg.exe> angeben" }
	$Ffmpeg = $cmd.Source
}
if (-not (Test-Path $Ffmpeg)) { throw "ffmpeg nicht gefunden: $Ffmpeg" }
$ffprobe = Join-Path (Split-Path -Parent $Ffmpeg) "ffprobe.exe"
if (-not (Test-Path $ffprobe)) {
	$cmd = Get-Command ffprobe -ErrorAction SilentlyContinue
	$ffprobe = if ($cmd) { $cmd.Source } else { "" }
}

$version = (& $Ffmpeg -hide_banner -version | Select-Object -First 1)
Write-Host "ffmpeg: $Ffmpeg ($version)"
if (-not ((& $Ffmpeg -hide_banner -h decoder=indeo3 2>&1 | Out-String) -match "Decoder indeo3")) {
	throw "dieses ffmpeg hat keinen Indeo-3-Dekoder"
}
if (-not ((& $Ffmpeg -hide_banner -h encoder=mjpeg 2>&1 | Out-String) -match "Encoder mjpeg")) {
	throw "dieses ffmpeg hat keinen MJPEG-Encoder"
}

# Ströme einer Datei über ffprobe: Codec, Maße, gezählte Pakete (Bilder bzw. Tonblöcke).
function Get-StreamInfo([string]$File, [string]$Select) {
	$out = & $ffprobe -v error -select_streams $Select -count_packets `
		-show_entries "stream=codec_name,width,height,nb_read_packets" -of "default=noprint_wrappers=1" $File
	if ($LASTEXITCODE -ne 0) { return $null }
	$h = @{}
	foreach ($line in $out) { if ($line -match "^([a-z_]+)=(.*)$") { $h[$Matches[1]] = $Matches[2] } }
	return $h
}

# Prüft eine gewandelte Datei gegen ihr Original. Liefert $null, wenn alles passt, sonst den Grund.
function Test-Converted([string]$Dst, [string]$Src) {
	if (-not (Test-Path $Dst)) { return "fehlt" }
	$fs = [System.IO.File]::OpenRead($Dst)
	try {
		$head = New-Object byte[] 4096
		$n = $fs.Read($head, 0, $head.Length)
	} finally { $fs.Close() }
	$text = [System.Text.Encoding]::ASCII.GetString($head, 0, $n)
	if (-not $text.StartsWith("RIFF") -or $text.Substring(8, 4) -ne "AVI ") { return "keine AVI" }
	if (-not $text.Contains("MJPG")) { return "kein MJPG im Kopf" }
	if ($ffprobe) {
		$sv = Get-StreamInfo $Src "v:0"
		$dv = Get-StreamInfo $Dst "v:0"
		if (-not $dv) { return "ffprobe kann die Datei nicht lesen" }
		if ($dv.codec_name -ne "mjpeg") { return "Bild ist $($dv.codec_name)" }
		if ($dv.width -ne $sv.width -or $dv.height -ne $sv.height) { return "Maße $($dv.width)x$($dv.height) statt $($sv.width)x$($sv.height)" }
		if ($dv.nb_read_packets -ne $sv.nb_read_packets) { return "$($dv.nb_read_packets) Bilder statt $($sv.nb_read_packets)" }
		$sa = Get-StreamInfo $Src "a:0"
		$da = Get-StreamInfo $Dst "a:0"
		if ($sa -and $sa.codec_name) {
			if (-not $da -or $da.codec_name -ne $sa.codec_name) { return "Ton fehlt oder ist nicht kopiert" }
			if ($da.nb_read_packets -ne $sa.nb_read_packets) { return "$($da.nb_read_packets) Tonblöcke statt $($sa.nb_read_packets)" }
		}
	} else {
		# Ohne ffprobe: einmal ganz dekodieren lassen, Fehler zählen.
		$err = & $Ffmpeg -v error -nostdin -i $Dst -f null - 2>&1 | Out-String
		if ($LASTEXITCODE -ne 0 -or $err.Trim()) { return "ffmpeg meldet Fehler: $($err.Trim())" }
	}
	return $null
}

$names = "intro", "info", "out2", "outcomp"
$failed = 0
foreach ($name in $names) {
	$src = Join-Path $intro "$name.avi"
	$dst = Join-Path $Target "$name.avi"
	if (-not (Test-Path $src)) { Write-Warning "$src fehlt, übersprungen"; continue }
	if (-not $Force -and (Test-Path $dst)) {
		$why = Test-Converted $dst $src
		if (-not $why) { Write-Host "$name.avi: schon gewandelt, übersprungen"; continue }
		Write-Host "$name.avi: vorhandene Fassung unbrauchbar ($why), neu"
	}
	$tmp = "$dst.part"
	Write-Host "$name.avi: wandle nach $dst (MJPEG q $Quality, Ton kopiert) ..."
	$watch = [System.Diagnostics.Stopwatch]::StartNew()
	& $Ffmpeg -hide_banner -loglevel error -nostdin -y -i $src -map 0:v:0 -map "0:a:0?" `
		-c:v mjpeg -pix_fmt yuvj420p -q:v $Quality -c:a copy -fps_mode cfr -f avi $tmp
	if ($LASTEXITCODE -ne 0) {
		Remove-Item -Force -ErrorAction SilentlyContinue $tmp
		Write-Warning "$name.avi: ffmpeg fehlgeschlagen (Rückgabe $LASTEXITCODE)"
		$failed++
		continue
	}
	$why = Test-Converted $tmp $src
	if ($why) {
		Remove-Item -Force $tmp
		Write-Warning "$name.avi: Prüfung fehlgeschlagen ($why)"
		$failed++
		continue
	}
	Move-Item -Force $tmp $dst
	$mb = (Get-Item $dst).Length / 1MB
	Write-Host ("{0}.avi: fertig, {1:N1} MB, {2:N0} s" -f $name, $mb, $watch.Elapsed.TotalSeconds)
}
if ($failed) { throw "$failed Film(e) nicht gewandelt" }
Write-Host "Ziel: $Target"
