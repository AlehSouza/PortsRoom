#!/usr/bin/env bash
# PortsRoom: builds "The Legend of Zelda - Ocarina of Time.exe" for 64-bit Windows (MinGW-w64).
# Uses the shared N64 frontend + mupen64plus-next core in ports/n64-common (see build_game.sh there).
#   ./build_windows.sh                            public package, no game data (dist/)
#   ./build_windows.sh --private-with-rom x.z64   PRIVATE exe with your ROM (dist-private/)
#   ./build_windows.sh --linux                    Linux test build: build/linux/oot --teste 1200 shot rom.z64
set -euo pipefail
export GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
export GAME_NAME="The Legend of Zelda - Ocarina of Time"
export GAME_ID=oot
exec "$GAME_DIR/../n64-common/build_game.sh" "$@"
