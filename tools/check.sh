#!/bin/sh
# Checks our own C++ code on macOS and Linux, the counterpart of tools/check.py for the pre-push hook (handbook 26):
#   sh tools/check.sh          clang-format over all files, a build with AddressSanitizer, clang-tidy with the rules of
#                              .clang-tidy over the changed .cpp, the tests without game data
#   sh tools/check.sh --all    clang-tidy over all .cpp of the build
#   sh tools/check.sh --fix    formats all files
# Without tools/build-mac.sh the project has no native build yet, then only the format is checked.
# Folders, extensions, test program and exceptions come from the constants at the top of tools/check.py, one source for both.
# tools/sauber.py --gate runs afterwards in the hook and reads the compile_commands.json of this build.
# Only Windows and the CI check: leaks, 32 bit, and the files that only the Windows build compiles.
# Template: re-playbook/templates/tools/check.sh, copied unchanged. CHECK_JOBS: compilers at once.
set -eu
cd "$(dirname "$0")/.."
BUILD=.local/build-check/posix  # tools/sauber.py reads it too
JOBS=${CHECK_JOBS:-6}

# Wheels from PyPI (github.com/ssciwr). clang-format in the version of Visual Studio 2022: another one formats
# differently. clang-tidy 19.1.5 has no wheel, 19.1.0.1 is the newest 19.x.
FORMAT="uvx --from clang-format==19.1.5 clang-format"
TIDY="uvx --from clang-tidy==19.1.0.1 clang-tidy"
# Off here, the CI has them all. They depend on the platform and gave false alarms on the Mac: 64 bit (Padding,
# misplaced-widening-cast), libc++ (NewDeleteLeaks with unique_ptr and function), Apple's headers
# (NullPassedToNonnull, any function called random), stand-ins for MSVC functions such as _wfopen
# (reserved-identifier).
TIDY_OFF="-clang-analyzer-optin.performance.Padding,-bugprone-misplaced-widening-cast"
TIDY_OFF="$TIDY_OFF,-clang-analyzer-cplusplus.NewDeleteLeaks"
TIDY_OFF="$TIDY_OFF,-clang-analyzer-nullability.NullPassedToNonnull,-clang-analyzer-security.insecureAPI.rand"
TIDY_OFF="$TIDY_OFF,-bugprone-reserved-identifier"

fail() { echo "check.sh: $1" >&2; exit 1; }
setting() { sed -n "s/^$1 = \"\\([^\"]*\\)\".*/\\1/p" tools/check.py; }
folders=$(setting FOLDERS)
extensions=$(setting EXTENSIONS)
if [ -z "$folders" ] || [ -z "$extensions" ]; then fail "FOLDERS or EXTENSIONS missing in tools/check.py"; fi
all=0
fix=0
case "${1:-}" in
  '') ;;
  --all) all=1 ;;
  --fix) fix=1 ;;
  *) fail "unknown option $1 (--all, --fix)" ;;
esac

sources=$(git ls-files --cached --others --exclude-standard | grep -E "^($folders)/.*\\.($extensions)\$" |
  while read -r f; do if [ -f "$f" ]; then printf '%s\n' "$f"; fi; done)
[ -n "$sources" ] || fail "no source files under $folders"
format() { printf '%s\n' "$sources" | tr '\n' '\0' | xargs -0 $FORMAT "$@"; }

if [ $fix = 1 ]; then
  format -i
  format -i  # trailing comments only settle in the second pass, as in check.py
  exit 0
fi

echo "== check: format"
format --dry-run --Werror || fail "format differs, run: sh tools/check.sh --fix"

if [ ! -f tools/build-mac.sh ]; then
  echo "check: format is good, no native build yet: lint and tests run on Windows and in the CI"
  exit 0
fi

echo "== check: build"
mkdir -p "$BUILD/no-game"
log="$BUILD/build.log"
# The define is what MSVC sets: tests skip cases with it that do not work with AddressSanitizer.
# All programs in one folder as deep as .local/bin-asan of check.py: tests start the game beside them and find the
# repo two folders up.
sanitize="-fsanitize=address -fno-omit-frame-pointer -D__SANITIZE_ADDRESS__=1"
if ! { cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  "-DCMAKE_C_FLAGS=$sanitize" "-DCMAKE_CXX_FLAGS=$sanitize" "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$PWD/.local/bin-posix" &&
  nice cmake --build "$BUILD" --parallel "$JOBS"; } > "$log" 2>&1; then
  grep -E "error|Error" "$log" >&2 || tail -n 40 "$log" >&2
  fail "build failed, whole output in $log"
fi

# The files changed since origin/master, like check.py. Not since @{push}: that is the card's branch, after a rebase far behind.
# Pure format commits (.git-blame-ignore-revs) do not count.
changed_files() {
  from=$(git merge-base HEAD origin/master 2>/dev/null) || from=$(git merge-base HEAD '@{push}' 2>/dev/null) || from=""
  if [ $all = 1 ] || [ -z "$from" ]; then printf '%s\n' "$sources"; return; fi
  for commit in $(git rev-list "$from..HEAD"); do
    if [ -f .git-blame-ignore-revs ] && grep -q "^$commit" .git-blame-ignore-revs; then continue; fi
    git diff-tree --no-commit-id --name-only -r --diff-filter=ACMR "$commit"
  done
  git diff --name-only --diff-filter=ACMR HEAD
  git ls-files --others --exclude-standard
}

echo "== check: tidy"
skip=$(setting TIDY_SKIP)
root=$(pwd -P)
files=$(changed_files | sort -u | grep -E '\.(c|cpp)$' | grep -vE "${skip:-^$}" |
  while read -r f; do
    if printf '%s\n' "$sources" | grep -qxF "$f" && grep -qF "\"file\": \"$root/$f\"" "$BUILD/compile_commands.json"; then
      printf '%s\n' "$f"
    fi
  done)
if [ -z "$files" ]; then
  echo "no changed .cpp of this build"
else
  # Without output a clang-tidy that does not start would look like clean code.
  $TIDY --version > /dev/null || fail "clang-tidy does not start: $TIDY --version"
  sdk=""
  if [ "$(uname -s)" = Darwin ]; then sdk="--extra-arg=-isysroot$(xcrun --show-sdk-path)"; fi  # the wheel does not know it
  echo "$(printf '%s\n' "$files" | wc -l | tr -d ' ') files"
  if ! printf '%s\n' "$files" | tr '\n' '\0' |
    nice xargs -0 -n 1 -P "$JOBS" $TIDY -p "$BUILD" --quiet "--checks=$TIDY_OFF" ${sdk:+"$sdk"} > "$BUILD/tidy.log" 2>&1; then
    grep -vE '^[0-9]+ warnings? |^Suppressed|^Use -' "$BUILD/tidy.log" >&2
    fail "clang-tidy has findings"
  fi
fi

echo "== check: asan"
background=$(setting BACKGROUND_ENV)
[ -n "$background" ] || fail "BACKGROUND_ENV missing in tools/check.py"
name=$(sed -n 's/^TEST_EXE = .*\/\([A-Za-z0-9_-]*\)\.exe".*/\1/p' tools/check.py)
program=.local/bin-posix/$name
[ -x "$program" ] || program="$BUILD/bin/$name"  # a CMakeLists.txt that sets the folder itself
if [ -z "$name" ] || [ ! -x "$program" ]; then fail "test program '$name' (TEST_EXE in tools/check.py) is not in .local/bin-posix"; fi
unset ASAN_OPTIONS
# To name the lines of a finding AddressSanitizer attaches atos to the program. Without developer mode macOS then waits
# for a permission nobody sees, and the push hangs. So it prints addresses, and atos reads the lines from the file.
if [ "$(uname -s)" = Darwin ]; then export ASAN_OPTIONS=symbolize=0; fi
log="$BUILD/tests.log"
# An empty folder instead of the game: the cases that need its data are skipped, as in the hook on Windows.
if ! env "$background=1" SDL_AUDIODRIVER=dummy nice "$program" "$BUILD/no-game" > "$log" 2>&1 < /dev/null; then
  grep -E '^FAIL' "$log" >&2 || true
  if grep -q 'ERROR: AddressSanitizer' "$log"; then
    sed -n '/ERROR: AddressSanitizer/,/^SUMMARY/p' "$log" | head -n 60 >&2
    addresses=$(sed -n "s/.*[/(]$name:[a-z0-9_]*[+]\(0x[0-9a-f]*\)).*/\1/p" "$log" | head -n 20)
    if [ -n "$addresses" ] && [ "$(uname -s)" = Darwin ]; then
      echo "== these addresses in $name:" >&2
      atos -o "$program" $addresses < /dev/null >&2 || true
    fi
  else
    tail -n 40 "$log" >&2
  fi
  fail "tests failed, whole output in $log"
fi
tail -n 2 "$log"
# The cases with game data that the change can break (tools/affected.py), the cheapest 90 s of them, only where the game
# data is (game_dir of .local/machine.json, as tools/affected_rules.py reads it).
game=$(uv run --no-project python -I -c "import sys; sys.path.insert(0, 'tools'); import affected_rules; print(affected_rules.GAME)" < /dev/null)
if [ -f tools/affected.py ] && [ -n "$game" ] && [ -f "$game/fixed.pal" ]; then
  echo "== check: affected"
  uv run --no-project python -I tools/affected.py --run --budget 90 < /dev/null || fail "tests of the change failed (tools/affected.py)"
fi
echo "check: all good (format, tidy, asan, affected)"
