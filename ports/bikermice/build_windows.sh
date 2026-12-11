#!/usr/bin/env bash
# PortsRoom: builds "Biker Mice from Mars.exe" for 64-bit Windows (MinGW-w64).
# Uses the shared SNES frontend + snes9x core in ports/snes-common (see build_game.sh there).
#   ./build_windows.sh                            public package, no game data (dist/)
#   ./build_windows.sh --private-with-rom x.smc   PRIVATE exe with your ROM (dist-private/)
#   ./build_windows.sh --linux                    Linux test build: build/linux/bikermice --teste 2400 shot rom.smc
set -euo pipefail
export GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
export GAME_NAME="Biker Mice from Mars"
export GAME_ID=bikermice
exec "$GAME_DIR/../snes-common/build_game.sh" "$@"
