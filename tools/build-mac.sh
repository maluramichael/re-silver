#!/bin/sh
# Baut re-silver nativ auf macOS (Apple Silicon oder Intel) mit clang und SDL2 (docs/macos.md).
#   tools/build-mac.sh [-t]          baut nach .local/build-mac, Ergebnis in .local/bin-mac; -t läuft danach silver_test
# Spieldaten: Ordner aus .local/machine.json ("game_dir") oder Umgebungsvariable SILVER_GAME_DIR.
# anvil (gemeinsamer Code) kommt per FetchContent auf dem Tag aus CMakeLists.txt; ANVIL_DIR=<pfad> nimmt stattdessen einen
# lokalen Checkout (FETCHCONTENT_SOURCE_DIR_ANVIL).
# Voraussetzung: brew install cmake sdl2 (cmake 3.20 oder neuer).
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-mac"
bin="$root/.local/bin-mac"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$bin" \
  ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel "$(sysctl -n hw.ncpu)"
if [ "${1:-}" = "-t" ]; then
  game=${SILVER_GAME_DIR:-}
  if [ -z "$game" ] && [ -f "$root/.local/machine.json" ]; then
    game=$(sed -n 's/.*"game_dir"[^"]*"\([^"]*\)".*/\1/p' "$root/.local/machine.json")
  fi
  "$bin/silver_test" "${game:-.}"
fi
