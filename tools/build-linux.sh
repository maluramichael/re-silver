#!/bin/sh
# Builds re-silver natively on Linux with clang or gcc and SDL2 (docs/linux.md), the counterpart of tools/build-mac.sh.
#   tools/build-linux.sh [-t] [-i]   builds in .local/build-linux, programs in .local/bin-linux; -t then runs silver_test,
#                                    -i copies game and launcher beside the game data
# Game folder for test and installation: SILVER_GAME_DIR, else "game_dir" of .local/machine.json, else ~/Games/silver.
# ANVIL_DIR=<path> takes a local checkout of anvil instead of the tag in CMakeLists.txt, JOBS=<n> limits the build.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-linux"
bin="$root/.local/bin-linux"
test=0 install=0
for opt in "$@"; do
  case "$opt" in
    -t) test=1 ;;
    -i) install=1 ;;
    *) echo "unknown option $opt (-t, -i)" >&2; exit 2 ;;
  esac
done
game=${SILVER_GAME_DIR:-}
if [ -z "$game" ] && [ -f "$root/.local/machine.json" ]; then
  game=$(sed -n 's/.*"game_dir"[^"]*"\([^"]*\)".*/\1/p' "$root/.local/machine.json")
fi
game=${game:-$HOME/Games/silver}
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$bin" \
  ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel "${JOBS:-$(nproc)}"
if [ "$test" = 1 ]; then
  SILVER_BACKGROUND=1 SDL_AUDIODRIVER=dummy "$bin/silver_test" "$game"
fi
if [ "$install" = 1 ]; then
  [ -f "$game/fixed.pal" ] || { echo "no game data in $game (fixed.pal is missing)" >&2; exit 1; }
  # The data has a folder "silver", so the game is re-silver there. A program that runs keeps its old file.
  cp --remove-destination "$bin/silver" "$game/re-silver"
  cp --remove-destination "$bin/re-silver-launcher" "$game/"
  cp -R "$bin/routes" "$game/"  # -showcase reads them beside the program
  echo "installed: $game/re-silver-launcher"
fi
