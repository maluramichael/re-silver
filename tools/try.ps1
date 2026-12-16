# Frisch Gebautes direkt anspielen: startet silver.exe an der Stelle, um die es geht, ohne Menü und Intro, mit echter
# Maus und Tastatur. Die Stellen stehen in tools/try.txt (eine Zeile je Merkmal). Ohne Namen kommt die Auswahl.
#   pwsh -File tools/try.ps1                  Liste, Nummer eingeben
#   pwsh -File tools/try.ps1 keller           direkt starten
#   pwsh -File tools/try.ps1 keller -Shot     unsichtbar: nach ein paar Sekunden ein Bild unter .local/shots, dann Ende
#   pwsh -File tools/try.ps1 alle             alle Stellen gleichzeitig, jede in ihrem Fenster
#   pwsh -File tools/try.ps1 zuschauen [-Count 4] [-Speed 8]   Autopiloten mit eigenem Startwert als Kacheln nebeneinander,
#                                             ohne Fokus und Ton; Esc oder X beendet einen
# -Card <nr> legt das Bild von -Shot zusätzlich nach ~/.claude/screenshots/re-silver/<nr>/.
# Vorlage: re-playbook templates, Referenz re-sacredgold tools/try.ps1.
param([string]$Name = "", [switch]$Shot, [int]$Count = 4, [string]$Speed = "8", [string]$Card = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
$game = (Get-MachineConfig $repo).game_dir
$bin = Join-Path $repo ".local/bin"
$exe = Join-Path $bin "silver.exe"
if (-not (Test-Path $exe)) { throw "silver.exe fehlt: pwsh -File tools/build.ps1" }

$presets = [ordered]@{}
foreach ($line in Get-Content -Encoding utf8 (Join-Path $PSScriptRoot "try.txt")) {
	if (-not $line.Trim() -or $line.StartsWith("#")) { continue }
	$n, $text, $extra = $line.Split("|")
	$presets[$n] = @{ name = $n; text = $text; args = @($extra.Split(" ", [StringSplitOptions]::RemoveEmptyEntries)) }
}
if (-not $Name) {
	$i = 0
	foreach ($k in $presets.Keys) { $i++; Write-Host ("{0}  {1,-10} {2}" -f $i, $k, $presets[$k].text) }
	Write-Host "   alle       alle gleichzeitig"
	Write-Host "   zuschauen  Autopiloten als Kacheln"
	$pick = Read-Host "Nummer oder Name"
	$Name = if ($pick -match "^\d+$") { @($presets.Keys)[[int]$pick - 1] } else { $pick }
}

function Start-Spot($spot) {
	$a = @("-data", "`"$game`"") + $spot.args
	if ($Shot) {
		$shots = Join-Path $repo ".local/shots"
		New-Item -ItemType Directory -Force $shots | Out-Null
		$file = (Join-Path $shots "try-$($spot.name).bmp").Replace('\', '/')
		$a += @("-shot", $file, "-shot-at", "3", "-quit", "6")   # -shot setzt den Hintergrundmodus selbst
	}
	$proc = Start-Process -FilePath $exe -ArgumentList $a -WorkingDirectory $bin -PassThru
	if (-not $Shot) { return }
	if (-not $proc.WaitForExit(120000)) { $proc.Kill(); throw "try: nach 120 s abgebrochen" }
	Write-Host "Bild: $file (Code $($proc.ExitCode))"
	if ($Card) {
		$keep = Join-Path $HOME ".claude/screenshots/re-silver/$Card"
		New-Item -ItemType Directory -Force $keep | Out-Null
		Copy-Item $file $keep -Force
	}
}

if ($Name -eq "zuschauen") {
	# Kacheln in echten Pixeln über den Hauptbildschirm, die Taskleiste bleibt frei.
	$card = Get-CimInstance Win32_VideoController | Where-Object CurrentHorizontalResolution | Select-Object -First 1
	$cols = [int][Math]::Ceiling([Math]::Sqrt($Count))
	$rows = [int][Math]::Ceiling($Count / $cols)
	$w = [int]($card.CurrentHorizontalResolution / $cols)
	$h = [int](($card.CurrentVerticalResolution - 80) / $rows)
	for ($n = 0; $n -lt $Count; $n++) {
		$x = ($n % $cols) * $w
		$y = [int][Math]::Floor($n / $cols) * $h
		$a = @("-showcase", "-showcase-window", "$x,$y,$w,$h", "-showcase-speed", $Speed, "-autopilot-seed", "$($n + 1)",
			"-data", "`"$game`"")
		Start-Process -FilePath $exe -ArgumentList $a -WorkingDirectory $bin
	}
	return
}
if ($Name -eq "alle") { foreach ($k in $presets.Keys) { Start-Spot $presets[$k] }; return }
if (-not $presets.Contains($Name)) { throw "unbekannt: $Name (es gibt: $($presets.Keys -join ', '), alle, zuschauen)" }
Start-Spot $presets[$Name]
