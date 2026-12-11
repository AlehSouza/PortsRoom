#!/usr/bin/env bash
# PortsRoom: builds "Legacy of Kain - Soul Reaver.exe" for 64-bit Windows (MinGW-w64).
# Uses the shared PS1 frontend + PCSX-ReARMed core in ports/psx-common (see build_game.sh there).
#   ./build_windows.sh           package without game data (dist/)
#   ./build_windows.sh --linux   Linux test build: build/linux/soulreaver --teste 3000 shot disc.cue
#   ./build_windows.sh --mac     macOS .app (run on a Mac): dist-mac/
set -euo pipefail
export GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
export GAME_NAME="Legacy of Kain - Soul Reaver"
export GAME_ID=soulreaver
exec "$GAME_DIR/../psx-common/build_game.sh" "$@"
