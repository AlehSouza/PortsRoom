#!/usr/bin/env bash
# PortsRoom: builds "Metal Warriors.exe" for 64-bit Windows (MinGW-w64).
# Uses the shared SNES frontend + snes9x core in ports/snes-common (see build_game.sh there).
#   ./build_windows.sh                            public package, no game data (dist/)
#   ./build_windows.sh --private-with-rom x.smc   PRIVATE exe with your ROM (dist-private/)
#   ./build_windows.sh --linux                    Linux test build: build/linux/metalwarriors --teste 2400 shot rom.smc
set -euo pipefail
export GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
export GAME_NAME="Metal Warriors"
export GAME_ID=metalwarriors
exec "$GAME_DIR/../snes-common/build_game.sh" "$@"
