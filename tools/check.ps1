# Prüft den eigenen C++-Code: Format, Lint, Tests mit AddressSanitizer, Leckprüfung (HANDBUCH.md Abschnitt 26).
#   pwsh -File tools/check.ps1                 Format (alle), Lint (geänderte), Tests mit ASan ohne Spieldaten (Pre-Push)
#   pwsh -File tools/check.ps1 -Full           dazu die Leckprüfung, Tests mit Spieldaten, wenn vorhanden (CI)
#   pwsh -File tools/check.ps1 -Fix            formatiert alle Dateien
#   pwsh -File tools/check.ps1 -Only format,tidy [-All]     einzelne Schritte; -All: Lint über alle Dateien
#   -Base <ref>   womit "geändert" verglichen wird (Vorgabe: der zuletzt gepushte Stand des Zweigs, sonst origin/master)
# Alle Werkzeuge kommen aus Visual Studio 2022 (clang-format, clang-tidy, Ninja, v143 mit ASan), nichts aus dem PATH,
# damit lokal und auf GitHub dieselben Fassungen laufen. Prüf-Builds liegen in .local/build-check (höchstens 4 Jobs).
# Vorlage: re-playbook/templates/tools/check.ps1. Im Projekt nur den Block "Projekt" anpassen.
param([string[]]$Only = @(), [switch]$Full, [switch]$Fix, [switch]$All, [string]$Base = "")
$ErrorActionPreference = "Stop"

# Projekt
$Arch = "x86"                          # x64 für Projekte ohne XP-Ziel
$Folders = "engine|app|launcher|setup|tests|common"   # eigener Code
$Extensions = "c|cpp|h"
$TestExe = ".local/bin-{0}/silver_test.exe"   # {0} = asan oder leak; alle Exes der Prüf-Builds liegen dort (ReCheck.cmake)
$DataDir = ".local/game"               # Spielordner; nur mit -Full, sonst laufen die Tests ohne Spieldaten
# re-silver: der Spielordner steht in .local/machine.json (game_dir, auch aus Worktrees), auf GitHub gibt es die nicht.
try { . (Join-Path $PSScriptRoot "machine.ps1"); $game = (Get-MachineConfig (Split-Path -Parent $PSScriptRoot)).game_dir; if ($game) { $DataDir = $game } } catch {}
$TestArgs = @("{data}")                # silver_test.exe <spielordner> [filter] (common/re/test_main)
$BackgroundEnv = "SILVER_BACKGROUND"   # Abschnitt 18
$CmakeArgs = @()
$DataEnv = ""                          # eigener Testrahmen: Spielordner als Umgebungsvariable (nur mit -Full gesetzt)
$BuildTarget = @()                     # nur dieses Ziel bauen (z. B. das Testprogramm), leer = alles
$AsanOptions = ""                      # z. B. "quarantine_size_mb=32"; nie continue_on_error=1 (endet mit 0)
$TidySkip = ""                         # Muster für Dateien ohne Lint (Hook-Nachbauten), z. B. "^src/.*/game/"
$TestEnv = @{ SILVER_TEST_MEM_MB = "3072" }   # ASan mit Spieldaten braucht mehr (-Full)
$BuildLock = ""                        # Mutex von tools/build.ps1, z. B. "Global\SPIEL-build"

$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo
# Drosselung: der Rechner wird nebenher benutzt.
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'
# In einem Worktree liegen die Spieldaten im Hauptarbeitsbaum.
if (-not (Test-Path $DataDir)) { $DataDir = Join-Path (Split-Path -Parent (git rev-parse --path-format=absolute --git-common-dir)) $DataDir }
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -version "[17.0,18.0)" -property installationPath
if (-not $vs) { throw "Visual Studio 2022 fehlt" }
$llvm = "$vs\VC\Tools\Llvm\x64\bin"
if (-not (Test-Path "$llvm\clang-tidy.exe")) { throw "clang-format/clang-tidy fehlen (Visual-Studio-Komponente 'C++ Clang tools for Windows')" }

$steps = if ($Fix) { @("format") } elseif ($Only.Count) { $Only -split "," } elseif ($Full) { @("format", "tidy", "asan", "leak") } else { @("format", "tidy", "asan") }
$sources = @(git ls-files --cached --others --exclude-standard | Where-Object { $_ -match "^($Folders)/.*\.($Extensions)$" -and (Test-Path $_) })
if (-not $sources) { throw "keine Quelldateien unter $Folders" }

function Import-VcEnv {
	if ($script:vcLoaded) { return }
	$lines = cmd.exe /c "call `"$vs\VC\Auxiliary\Build\vcvarsall.bat`" $Arch >nul 2>&1 && set"
	if ($LASTEXITCODE -ne 0) { throw "vcvarsall $Arch fehlgeschlagen" }
	foreach ($l in $lines) { if ($l -match '^([^=]+)=(.*)$') { Set-Item "env:$($Matches[1])" $Matches[2] } }
	$script:vcLoaded = $true
}

function Initialize-Build([string]$mode) {
	Import-VcEnv
	$dir = ".local/build-check/$mode"
	$type = if ($mode -eq "leak") { "Debug" } else { "RelWithDebInfo" }
	$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
	if (-not $cmake) { $cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" }
	$ninja = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
	# cl ausdrücklich: liegt ein MinGW im PATH, nimmt CMake mit Ninja sonst g++.
	& $cmake -S . -B $dir -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl "-DCMAKE_BUILD_TYPE=$type" "-DRE_CHECK=$mode" @CmakeArgs | Out-Host
	if ($LASTEXITCODE -ne 0) { throw "cmake ($mode) fehlgeschlagen" }
	$script:cmakeExe = $cmake
	return $dir
}

function Invoke-Tests([string]$mode) {
	$dir = Initialize-Build $mode
	# Höchstens zwei schwere Builds gleichzeitig auf dem Rechner (HANDBUCH.md Abschnitt 1).
	# Nie unbegrenzt warten: wer eine Sperre nie freigibt, hinge sonst den Hook für immer.
	$mutex = $null; $locked = $false
	if ($BuildLock) {
		$mutex = [System.Threading.Mutex]::new($false, $BuildLock)
		try { $locked = $mutex.WaitOne(300000) } catch [System.Threading.AbandonedMutexException] { $locked = $true }
		if (-not $locked) { Write-Host "Build-Sperre $BuildLock nach 5 min noch belegt, baue trotzdem" }
	}
	$gate = [System.Threading.Semaphore]::new(2, 2, "re-build")
	$gated = $gate.WaitOne(1800000)
	if (-not $gated) { Write-Host "nach 30 min noch zwei andere Builds, baue trotzdem" }
	# -k 0: alle Fehler eines Laufs zeigen, nicht nur den ersten.
	$target = if (@($BuildTarget).Count) { @("--target") + @($BuildTarget) } else { @() }
	try { & $script:cmakeExe --build $dir -j 4 @target -- -k 0 | Out-Host; $built = $LASTEXITCODE }
	finally {
		if ($gated) { $null = $gate.Release() }; $gate.Dispose()
		if ($locked) { $mutex.ReleaseMutex() }; if ($mutex) { $mutex.Dispose() }
	}
	if ($built -ne 0) { throw "Build ($mode) fehlgeschlagen" }
	Set-Item "env:$BackgroundEnv" "1"
	# Ohne -Full (Pre-Push) ein leerer Ordner: die Daten-Fälle unter ASan wären bei jedem Push zu viel Last.
	$data = $DataDir
	if (-not $Full) { $data = ".local/build-check/ohne-daten"; New-Item -ItemType Directory -Force $data | Out-Null }
	foreach ($name in $TestEnv.Keys) { Set-Item "env:$name" $TestEnv[$name] }
	foreach ($exe in @($TestExe)) {
	$watch = [Diagnostics.Stopwatch]::StartNew()
	# Fremde ASAN_OPTIONS nie übernehmen: continue_on_error=1 listet Funde und endet trotzdem mit 0.
	Remove-Item env:ASAN_OPTIONS -ErrorAction SilentlyContinue
	if ($AsanOptions) { $env:ASAN_OPTIONS = $AsanOptions }
	# Ohne -Full fehlt die Variable ganz: so werden Daten-Fälle übersprungen statt an einem leeren Ordner zu scheitern.
	if ($DataEnv) {
		Remove-Item "env:$DataEnv" -ErrorAction SilentlyContinue
		if ($Full -and (Test-Path $DataDir)) { Set-Item "env:$DataEnv" ([IO.Path]::GetFullPath($DataDir, $repo)) }
	}
	& (Join-Path $repo ($exe -f $mode)) @($TestArgs | ForEach-Object { $_.Replace("{data}", $data) }) | Tee-Object -Variable output | Out-Host
	$code = $LASTEXITCODE
	Write-Host ("Tests ($mode): {0:n0} s" -f $watch.Elapsed.TotalSeconds)
	if ($code -ne 0) { throw "Tests ($mode) fehlgeschlagen, Exitcode $code" }
	if ($mode -eq "leak") {
		# Die Zeile kommt aus re::leaked_bytes (common/include/re/leak_check.h). Fehlt sie, wurde nichts gemessen.
		$m = $output | Select-String '^leaks: (\d+) bytes in (\d+) measurements' | Select-Object -Last 1
		if (-not $m -or [long]$m.Matches[0].Groups[2].Value -eq 0) { throw "Leckprüfung hat nichts gemessen: das Testprogramm muss jeden Fall über re::leaked_bytes laufen lassen (HANDBUCH.md Abschnitt 26)" }
		if ([long]$m.Matches[0].Groups[1].Value -gt 0) { throw "Leckprüfung: $($m.Matches[0].Groups[1].Value) Byte liegen geblieben" }
	}
	}
}

foreach ($step in $steps) {
	Write-Host "== check: $step"
	switch ($step) {
		"format" {
			& "$llvm\clang-format.exe" --version | Out-Host   # lokal und auf GitHub muss dieselbe Fassung stehen
			$bad = $false
			for ($i = 0; $i -lt $sources.Count; $i += 50) {
				$batch = $sources[$i..([Math]::Min($i + 49, $sources.Count - 1))]
				# -Fix zweimal: nachgestellte Kommentare hinter aufgebrochenen Einzeilern sitzen erst beim zweiten Mal richtig.
				if ($Fix) { & "$llvm\clang-format.exe" -i @batch; & "$llvm\clang-format.exe" -i @batch } else { & "$llvm\clang-format.exe" --dry-run --Werror @batch }
				if ($LASTEXITCODE -ne 0) { $bad = $true }
			}
			if ($bad) { throw "Format weicht ab: pwsh -File tools/check.ps1 -Fix" }
			# Gemeinsamer Code (Abschnitt 27) darf im Projekt nicht abweichen.
			if ((Test-Path common/MANIFEST) -and -not $Fix) {
				pwsh -NoProfile -File "$PSScriptRoot/sync-common.ps1" -Check | Out-Host
				if ($LASTEXITCODE -ne 0) { throw "common/ weicht vom Playbook ab: pwsh -File tools/sync-common.ps1" }
			}
		}
		"tidy" {
			$files = $sources
			if (-not $All) {
				$from = $null
				foreach ($ref in $(if ($Base) { $Base } else { "@{push}", "origin/master" })) {
					$from = git merge-base HEAD $ref 2>$null
					if ($from) { break }
				}
				if (-not $from) { Write-Host "keine Vergleichsbasis gefunden, prüfe alle Dateien" }
				else {
					# Reine Format-Commits (.git-blame-ignore-revs, volle Hashes) zählen nicht als Änderung, sonst wäre nach
					# dem ersten "Format" jede Datei neu und jeder alte Lint-Fund Pflicht.
					$skip = @(if (Test-Path .git-blame-ignore-revs) { Get-Content .git-blame-ignore-revs | Where-Object { $_ -match '^[0-9a-f]{40}' } })
					$changed = @(git rev-list "$from..HEAD" | Where-Object { $skip -notcontains $_ } | ForEach-Object { git diff-tree --no-commit-id --name-only -r --diff-filter=ACMR $_ })
					$changed += @(git diff --name-only --diff-filter=ACMR HEAD) + @(git ls-files --others --exclude-standard)
					$files = @($sources | Where-Object { $changed -contains $_ })
				}
			}
			# ponytail: Header werden nur über eine geprüfte .cpp mitgeprüft; reine Header-Änderungen fängt -All.
			$files = @($files | Where-Object { $_ -match '\.(c|cpp)$' -and (-not $TidySkip -or $_ -notmatch $TidySkip) })
			if (-not $files) { Write-Host "keine geänderten .cpp"; continue }
			$dir = Initialize-Build "asan"
			$db = @((Get-Content "$dir/compile_commands.json" -Raw | ConvertFrom-Json).file | ForEach-Object { [IO.Path]::GetFullPath($_) })
			$files = @($files | Where-Object { $db -contains [IO.Path]::GetFullPath((Join-Path $repo $_)) })
			if (-not $files) { Write-Host "geänderte Dateien gehören zu keinem Ziel"; continue }
			$m = if ($Arch -eq "x86") { "--extra-arg=-m32" } else { "--extra-arg=-m64" }
			Write-Host "$($files.Count) Dateien"
			# Höchstens 4 gleichzeitig, wie beim Bauen.
			$found = @($files | ForEach-Object -ThrottleLimit 4 -Parallel {
					$out = & "$using:llvm\clang-tidy.exe" -p $using:dir --quiet $using:m $_ 2>&1 | Out-String
					if ($LASTEXITCODE -ne 0) { $out }
				})
			if ($found) { $found | Write-Host; throw "clang-tidy hat Funde in $($found.Count) Dateien" }
		}
		"asan" { Invoke-Tests "asan" }
		"leak" { Invoke-Tests "leak" }
		default { throw "unbekannter Schritt '$step' (format, tidy, asan, leak)" }
	}
}
Write-Host "check: alles in Ordnung"
