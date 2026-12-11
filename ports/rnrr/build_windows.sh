#!/usr/bin/env bash
# PortsRoom: builds "Rock n' Roll Racing.exe" for 64-bit Windows (MinGW-w64).
# Uses the shared SNES frontend + snes9x core in ports/snes-common (see build_game.sh there).
#   ./build_windows.sh                            public package, no game data (dist/)
#   ./build_windows.sh --private-with-rom x.smc   PRIVATE exe with your ROM (dist-private/)
#   ./build_windows.sh --linux                    Linux test build: build/linux/rnrr --teste 2400 shot rom.smc
set -euo pipefail
export GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
export GAME_NAME="Rock n' Roll Racing"
export GAME_ID=rnrr
exec "$GAME_DIR/../snes-common/build_game.sh" "$@"
