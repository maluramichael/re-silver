# Probe zum Speed-Modus (docs/module-ablauf.md): dieselbe Eingabe, derselbe Takt, dasselbe Bild. Jeder Fall läuft
# normal, mit -speed 8 und mit -headless; die Bilder müssen bytegleich sein. Braucht .local/bin/silver.exe und die
# Spieldaten. Immer eine Instanz zur Zeit, im Hintergrund und ohne Ton.
#   pwsh -File tools/probe-speed.ps1 [-Game <spielverzeichnis>] [-Out <ordner>]
param([string]$Game = "", [string]$Out = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
if (-not $Game) { $Game = (Get-MachineConfig $repo).game_dir }
if (-not $Out) { $Out = Join-Path $repo ".local/probe-speed" }
New-Item -ItemType Directory -Force $Out | Out-Null
$exe = Join-Path $repo ".local/bin/silver.exe"
$log = Join-Path $repo ".local/bin/silver.log"

$cases = @(
	# Raum mit Raumanimationen, Gehen, Magie und Gegner
	@{ name = "boiler"; tick = 450; args = @("-game", "gno/boilarea", "-orbs", "0,1", "-enemy", "fsgrunt:-1200,1000",
		"-input", "wait,1;click,200,330;wait,3;ctrlclick,420,260;wait,2;key,f1") },
	# Neues Spiel: Vorspiel, Davids Haus und Übungskampf mit beiden Autopiloten
	@{ name = "newgame"; tick = 3600; args = @("-game", "-autopilot", "-combat-bot") },
	# Spielablauf: Titelfilm, Hauptmenü, Spiel starten, Spielmenü
	@{ name = "shell"; tick = 500; args = @("-shell", "-skipintro", "-input", "wait,6;click,320,353;wait,8;key,esc") }
)
$modes = @(
	@{ name = "normal"; args = @() },
	@{ name = "speed8"; args = @("-speed", "8") },
	@{ name = "headless"; args = @("-headless") }
)

$env:SILVER_BACKGROUND = "1"
$failed = $false
try {
	foreach ($case in $cases) {
		$hashes = @{}
		foreach ($mode in $modes) {
			$shot = Join-Path $Out "$($case.name)-$($mode.name).bmp"
			if (Test-Path $shot) { Remove-Item $shot }
			$all = @("-data", $Game, "-mute", "-shot", $shot, "-shot-tick", $case.tick, "-quit-tick", $case.tick) + $case.args + $mode.args
			$line = ($all | ForEach-Object { if ("$_" -match '[\s;]') { "`"$_`"" } else { "$_" } }) -join " "
			$p = Start-Process -FilePath $exe -ArgumentList $line -PassThru
			if (-not $p.WaitForExit(600000)) { $p.Kill(); throw "$($case.name) $($mode.name): läuft nicht zu Ende" }
			if (-not (Test-Path $shot)) { throw "$($case.name) $($mode.name): kein Bild, siehe $log" }
			$hashes[$mode.name] = (Get-FileHash $shot -Algorithm SHA256).Hash
			$time = (Select-String -Path $log -Pattern "s Spielzeit in" | Select-Object -Last 1).Line
			Write-Host ("{0,-8} {1,-8} {2}  {3}" -f $case.name, $mode.name, $hashes[$mode.name].Substring(0, 12), $time)
		}
		if (($hashes.Values | Sort-Object -Unique).Count -ne 1) {
			Write-Host "FEHLER: $($case.name): die Bilder unterscheiden sich"
			$failed = $true
		}
	}
} finally {
	Remove-Item Env:SILVER_BACKGROUND
}
if ($failed) { throw "probe-speed fehlgeschlagen" }
Write-Host "alle Fälle bytegleich, Bilder in $Out"
