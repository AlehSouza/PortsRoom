#!/usr/bin/env bash
# PortsRoom: builds "God of War - Ghost of Sparta.exe" for 64-bit Windows (MinGW-w64).
# Uses the shared PSP frontend + PPSSPP core in ports/psp-common (see build_game.sh there).
#   ./build_windows.sh           package without game data (dist/)
#   ./build_windows.sh --linux   Linux test build: build/linux/gow --teste 3000 shot game.iso
set -euo pipefail
export GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
export GAME_NAME="God of War - Ghost of Sparta"
export GAME_ID=gow
exec "$GAME_DIR/../psp-common/build_game.sh" "$@"
