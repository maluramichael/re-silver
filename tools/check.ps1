# Prüft den eigenen C++-Code: Format, Lint, Tests mit AddressSanitizer, Leckprüfung (HANDBUCH.md Abschnitt 26).
#   pwsh -File tools/check.ps1                 Format (alle), Lint (geänderte), Tests mit ASan ohne Spieldaten (Pre-Push)
#   pwsh -File tools/check.ps1 -Full           dazu die Leckprüfung, Tests mit Spieldaten, wenn vorhanden (CI)
#   pwsh -File tools/check.ps1 -Fix            formatiert alle Dateien
#   pwsh -File tools/check.ps1 -Only format,tidy [-All]     einzelne Schritte; -All: Lint über alle Dateien
#   Step linux (a default step): builds the repo in WSL with clang, as .github/workflows/platforms.yml does.
#   -Base <ref>   womit "geändert" verglichen wird (Vorgabe: der zuletzt gepushte Stand des Zweigs, sonst origin/master)
# Alle Werkzeuge kommen aus Visual Studio 2022 (clang-format, clang-tidy, Ninja, v143 mit ASan), nichts aus dem PATH,
# damit lokal und auf GitHub dieselben Fassungen laufen. Prüf-Builds liegen in .local/build-check (höchstens 4 Jobs).
# Vorlage: re-playbook/templates/tools/check.ps1. Im Projekt nur den Block "Projekt" anpassen.
param([string[]]$Only = @(), [switch]$Full, [switch]$Fix, [switch]$All, [string]$Base = "")
$ErrorActionPreference = "Stop"

# Projekt
$Arch = "x86"                          # x64 für Projekte ohne XP-Ziel
$Folders = "engine|app|launcher|setup|tests"   # eigener Code
$Extensions = "c|cpp|h"
$TestExe = ".local/bin-{0}/silver_test.exe"   # {0} = asan oder leak; alle Exes der Prüf-Builds liegen dort (ReCheck.cmake)
$DataDir = ".local/game"               # Spielordner; nur mit -Full, sonst laufen die Tests ohne Spieldaten
# re-silver: der Spielordner steht in .local/machine.json (game_dir, auch aus Worktrees), auf GitHub gibt es die nicht.
try { . (Join-Path $PSScriptRoot "machine.ps1"); $game = (Get-MachineConfig (Split-Path -Parent $PSScriptRoot)).game_dir; if ($game) { $DataDir = $game } } catch {}
$TestArgs = @("{data}")                # silver_test.exe <spielordner> [filter] (anvil re_test_main)
$BackgroundEnv = "SILVER_BACKGROUND"   # Abschnitt 18
$CmakeArgs = @()
$DataEnv = ""                          # eigener Testrahmen: Spielordner als Umgebungsvariable (nur mit -Full gesetzt)
$BuildTarget = @()                     # nur dieses Ziel bauen (z. B. das Testprogramm), leer = alles
$AsanOptions = ""                      # z. B. "quarantine_size_mb=32"; nie continue_on_error=1 (endet mit 0)
$TidySkip = "[\\/]third_party[\\/]"       # Fremdcode (Lua aus anvil), wie in re-sacredgold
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

$steps = if ($Fix) { @("format") } elseif ($Only.Count) { $Only -split "," } elseif ($Full) { @("format", "tidy", "asan", "leak", "linux") } else { @("format", "tidy", "asan", "linux") }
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
		# Hat ein erhöhter Prozess (Build aus einer SSH-Sitzung) die Sperre angelegt, darf ein normaler sie nicht öffnen
		# ("Access to the path ... is denied"): warten, bis sie weg ist, im selben 5-min-Rahmen (re-sacredgold).
		$until = (Get-Date).AddMinutes(5)
		while (-not $mutex) {
			try { $mutex = [System.Threading.Mutex]::new($false, $BuildLock) }
			catch [System.UnauthorizedAccessException] {
				if ((Get-Date) -gt $until) { throw "Build-Sperre $BuildLock gehört seit 5 min einem erhöhten Prozess (Build aus SSH?): später erneut" }
				Start-Sleep -Seconds 5
			}
		}
		$left = [int][Math]::Max(0, ($until - (Get-Date)).TotalMilliseconds)
		try { $locked = $mutex.WaitOne($left) } catch [System.Threading.AbandonedMutexException] { $locked = $true }
		if (-not $locked) { $mutex.Dispose(); throw "Build-Sperre $BuildLock nach 5 min noch belegt: später erneut, nicht an der Grenze vorbei bauen" }
	}
	# Zwei Mutexe statt einer Semaphore: die Sperre eines abgeschossenen Prozesses gibt Windows als "abandoned" weiter.
	$slots = [System.Threading.WaitHandle[]]@([System.Threading.Mutex]::new($false, "re-build-slot-1"), [System.Threading.Mutex]::new($false, "re-build-slot-2"))
	try { $slot = [System.Threading.WaitHandle]::WaitAny($slots, 1800000) }
	catch [System.Threading.AbandonedMutexException] { $slot = $_.Exception.MutexIndex }
	if ($slot -eq [System.Threading.WaitHandle]::WaitTimeout) {
		$slots | ForEach-Object Dispose; if ($locked) { $mutex.ReleaseMutex() }; if ($mutex) { $mutex.Dispose() }
		throw "nach 30 min noch zwei andere Builds: später erneut"
	}
	# -k 0: alle Fehler eines Laufs zeigen, nicht nur den ersten.
	$targets = @($BuildTarget | Where-Object { $_ })   # auch "" aus einem älteren Projektblock heißt: alles
	$target = if ($targets.Count) { @("--target") + $targets } else { @() }
	try { & $script:cmakeExe --build $dir -j 4 @target -- -k 0 | Out-Host; $built = $LASTEXITCODE }
	finally {
		$slots[$slot].ReleaseMutex(); $slots | ForEach-Object Dispose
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
		# Die Zeile kommt aus re::leaked_bytes (anvil include/re/leak_check.h). Fehlt sie, wurde nichts gemessen.
		$m = $output | Select-String '^leaks: (\d+) bytes in (\d+) measurements' | Select-Object -Last 1
		if (-not $m -or [long]$m.Matches[0].Groups[2].Value -eq 0) { throw "Leckprüfung hat nichts gemessen: das Testprogramm muss jeden Fall über re::leaked_bytes laufen lassen (HANDBUCH.md Abschnitt 26)" }
		if ([long]$m.Matches[0].Groups[1].Value -gt 0) { throw "Leckprüfung: $($m.Matches[0].Groups[1].Value) Byte liegen geblieben" }
	}
	}
}

# GitHub builds every game on macOS and Linux too (.github/workflows/platforms.yml) and MSVC accepts things clang there
# refuses. The same build in WSL: clang, Release, the packages of that workflow. Without WSL it only says so.
# A hung WSL must not hold a push forever: every call has a time limit. $null means it ran into it.
function Invoke-Wsl([int]$seconds, [string[]]$arguments) {
	$start = [Diagnostics.ProcessStartInfo]::new("wsl.exe")
	foreach ($a in $arguments) { $start.ArgumentList.Add($a) }
	$process = [Diagnostics.Process]::Start($start)
	if ($process.WaitForExit($seconds * 1000)) { return $process.ExitCode }
	$process.Kill($true)
	return $null
}

function Invoke-Linux {
	$distro = "Ubuntu-24.04"
	# The registry, not "wsl -l": it answers even when WSL hangs.
	$installed = @(Get-ChildItem HKCU:\Software\Microsoft\Windows\CurrentVersion\Lxss -ErrorAction SilentlyContinue | Get-ItemProperty).DistributionName
	if ($installed -notcontains $distro) { Write-Host "no WSL distribution $distro, Linux build not checked: GitHub builds it after the push"; return }
	if ((Invoke-Wsl 120 @("-d", $distro, "--exec", "true")) -ne 0) { Write-Host "WSL distribution $distro does not start (try wsl --shutdown), Linux build not checked: GitHub builds it after the push"; return }
	# One mirror per game for all its worktrees: the folder of the main work tree names it.
	$name = Split-Path -Leaf (Split-Path -Parent (git rev-parse --path-format=absolute --git-common-dir))
	New-Item -ItemType Directory -Force .local/build-check | Out-Null
	$list = ".local/build-check/linux-files.txt"
	$files = @(git -c core.quotepath=off ls-files --cached --others --exclude-standard)
	[IO.File]::WriteAllText((Join-Path $repo $list), ($files -join "`n") + "`n")
	$sh = @'
set -e
export PATH=/usr/local/bin:/usr/bin:/bin
root="$HOME/.cache/re-check/$1"
list="$PWD/$2"
mkdir -p "$root/src"
exec 9> "$root/lock"
flock -w 900 9 || { echo "another Linux check of $1 has been running for 15 minutes"; exit 1; }
# Mirror on the Linux file system, shared by all worktrees. --checksum without --times: a file gets a new time only when
# its content changed, so Ninja rebuilds exactly that, whichever worktree it comes from.
timeout 600 rsync --links --checksum --files-from="$list" --ignore-missing-args . "$root/src/"
(cd "$root/src" && find . \( -type f -o -type l \) -printf '%P\n' | LC_ALL=C sort | LC_ALL=C comm -23 - <(LC_ALL=C sort "$list") | xargs -r -d '\n' rm -f --)
hint="packages: apt-get install -y clang cmake ninja-build rsync libsdl2-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev libpng-dev"
timeout 600 cmake -S "$root/src" -B "$root/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ > "$root/build.log" 2>&1 || { tail -n 30 "$root/build.log"; echo "$hint"; exit 1; }
timeout 1800 cmake --build "$root/build" --parallel 4 -- -k 0 > "$root/build.log" 2>&1 || { grep -v '^\[[0-9]*/[0-9]*\]' "$root/build.log" | grep -B 3 -A 6 -E 'error|FAILED' | cut -c 1-400 | head -n 60; echo "full log in WSL: $root/build.log"; exit 1; }
'@ -replace "`r", ""
	# At most two heavy builds on the machine. Two mutexes, not a semaphore: a killed process gives its slot back (NFS-6203).
	$slots = [System.Threading.WaitHandle[]]@([System.Threading.Mutex]::new($false, "re-build-slot-1"), [System.Threading.Mutex]::new($false, "re-build-slot-2"))
	try { $slot = [System.Threading.WaitHandle]::WaitAny($slots, 1800000) }
	catch [System.Threading.AbandonedMutexException] { $slot = $_.Exception.MutexIndex }
	if ($slot -eq [System.Threading.WaitHandle]::WaitTimeout) { $slots | ForEach-Object Dispose; throw "nach 30 min noch zwei andere Builds: später erneut" }
	$watch = [Diagnostics.Stopwatch]::StartNew()
	try { $built = Invoke-Wsl 2700 @("-d", $distro, "--cd", "$repo", "--exec", "bash", "-c", $sh, "check-linux", $name, $list) }
	finally { $slots[$slot].ReleaseMutex(); $slots | ForEach-Object Dispose }
	Write-Host ("Linux build: {0:n0} s" -f $watch.Elapsed.TotalSeconds)
	if ($null -eq $built) { throw "Linux build: WSL did not finish within 45 minutes (try wsl --shutdown)" }
	if ($built -ne 0) { throw "Linux build (clang in WSL) fehlgeschlagen" }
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
			# Konvention für öffentliche Nachbauten (Abschnitt 15): gültige .recomp.json.
			if ((Test-Path "$PSScriptRoot/check-recomp.ps1") -and -not $Fix) {
				pwsh -NoProfile -File "$PSScriptRoot/check-recomp.ps1" | Out-Host
				if ($LASTEXITCODE -ne 0) { throw ".recomp.json fehlt oder ist ungültig" }
			}
			# Eingecheckte Hooks ohne Benutzerpfad: "graphify hook install" schreibt einen hinein (Abschnitt 32).
			if (-not $Fix) {
				$private = git grep -nIE '[A-Za-z]:[\/]+Users[\/]' -- .githooks .claude/settings.json
				if ($private) { $private | Write-Host; throw "Benutzerpfad eingecheckt: in den Hooks _PINNED='' setzen" }
			}
			# Gemeinsamer Code (Abschnitt 27): anvil nur auf einem festen Tag vX.Y.Z, nie auf master oder einem Zweig.
			if (-not $Fix) {
				$decl = [regex]::Match((Get-Content CMakeLists.txt -Raw), '(?is)FetchContent_Declare\(\s*anvil\b[^)]*?\bGIT_TAG\s+([^\s)]+)')
				if (-not $decl.Success) { throw "CMakeLists.txt: FetchContent_Declare(anvil ... GIT_TAG ...) fehlt" }
				if ($decl.Groups[1].Value -notmatch '^v\d+\.\d+\.\d+$') { throw "anvil muss auf einem Tag vX.Y.Z stehen, nicht auf '$($decl.Groups[1].Value)': uv run --no-project python -I tools/anvil_bump.py --to <tag> --cmd <Bau und Tests>" }
				Write-Host "anvil $($decl.Groups[1].Value) (fester Tag)"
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
		"linux" { Invoke-Linux }
		default { throw "unbekannter Schritt '$step' (format, tidy, asan, leak, linux)" }
	}
}
Write-Host "check: alles in Ordnung"
