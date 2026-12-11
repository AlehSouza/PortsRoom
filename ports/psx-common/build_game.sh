#!/usr/bin/env bash
# PortsRoom: shared build for PlayStation (PS1) ports with the embedded PCSX-ReARMed core.
# Called by each game's build_windows.sh, which sets GAME_DIR (absolute), GAME_NAME (exe/window
# name) and GAME_ID (short id, used for the Linux test binary). The game folder holds
# src/game.h (GAME_* settings), src/<GAME_ID>.ico and LEIA-ME.txt.
#
# The core (libretro/pcsx_rearmed, GPLv2, software GPU "neon" with SSE, lightrec dynarec, HLE BIOS)
# is downloaded at a pinned commit and compiled once per platform into ports/psx-common/build/.
#
# The .exe never carries game data: a PS1 disc is far too big to embed (hundreds of MB), so the
# game uses the player's own disc image (.cue/.bin, .chd, .pbp) next to the .exe or asks for it.
#   build_windows.sh            -> dist/<GAME_NAME>/ and dist/<GAME_NAME>.zip
#   build_windows.sh --linux    -> build/linux/<GAME_ID>, for testing without a window:
#                                  build/linux/<GAME_ID> --teste 3000 shot disc.cue
#   build_windows.sh --mac      -> dist-mac/<GAME_NAME>.app (universal: Apple Silicon + Intel,
#                                  macOS 11+) and dist-mac/<GAME_NAME>-macOS.zip. Run it on a Mac
#                                  with the Xcode command line tools and cmake.
#
# Requirements (Ubuntu/Debian): sudo apt install mingw-w64 git curl zip  (Linux: libsdl2-dev)
set -euo pipefail
: "${GAME_DIR:?}" "${GAME_NAME:?}" "${GAME_ID:?}"
COMMON="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CORE_REPO=https://github.com/libretro/pcsx_rearmed.git
CORE_COMMIT=739260736b4d6ab22921ffd2391762476199c434

LINUX=0
while [ $# -gt 0 ]; do
  case "$1" in
    --linux) LINUX=1; shift;;
    --mac) exec "$COMMON/build_mac.sh";;
    *) echo "Unknown option: $1"; exit 1;;
  esac
done

cd "$GAME_DIR"
EXE_NAME="$GAME_NAME.exe"
SDL_VERSION="${SDL_VERSION:-2.30.10}"
JOBS="$(nproc)"

if [ "$LINUX" = 1 ]; then
  CC=gcc; CXX=g++; AR=ar; PLAT=linux
  CORE_MAKE="platform=unix"
  SDL_CFLAGS="$(sdl2-config --cflags)"; SDL_LIBS="$(sdl2-config --libs) -lpthread -ldl -lm"
else
  CC="${CC:-x86_64-w64-mingw32-gcc}"
  CXX="${CXX:-x86_64-w64-mingw32-g++}"
  AR="${AR:-x86_64-w64-mingw32-ar}"
  WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
  STRIP="${STRIP:-x86_64-w64-mingw32-strip}"
  PLAT=win64
  CORE_MAKE="platform=win ARCH=x86_64"
  SDL_DIR="$COMMON/build/SDL2-${SDL_VERSION}/x86_64-w64-mingw32"
  # SDL2 development package for MinGW (linked statically, so no SDL2.dll is needed).
  if [ ! -d "$SDL_DIR" ]; then
    echo ">> Downloading SDL2 ${SDL_VERSION} (mingw)"
    mkdir -p "$COMMON/build"
    curl -sSL -o "$COMMON/build/sdl2.tar.gz" \
      "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL2-devel-${SDL_VERSION}-mingw.tar.gz"
    tar -xzf "$COMMON/build/sdl2.tar.gz" -C "$COMMON/build"
  fi
  SDL_CFLAGS="-I${SDL_DIR}/include/SDL2 -Dmain=SDL_main"
  SDL_LIBS="-L${SDL_DIR}/lib -lmingw32 -lSDL2main -lSDL2 -lm -ldinput8 -ldxguid -ldxerr8
    -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 -lsetupapi -lversion -luuid
    -lcomdlg32 -lws2_32 -Wl,-Bstatic -lpthread"
fi
BUILD=build/$PLAT
mkdir -p "$BUILD"

# 1. The PS1 core: pinned source, compiled once per platform and cached.
CORE_DIR="$COMMON/build/$PLAT/pcsx_rearmed"
CORE_LIB="$CORE_DIR/portsroom_core.a"
if [ ! -f "$CORE_LIB" ]; then
  if [ ! -d "$CORE_DIR/.git" ]; then
    echo ">> Downloading the PS1 core (pcsx_rearmed @ ${CORE_COMMIT:0:7})"
    mkdir -p "$CORE_DIR"
    git -C "$CORE_DIR" init -q
    git -C "$CORE_DIR" fetch -q --depth 1 "$CORE_REPO" "$CORE_COMMIT"
    git -C "$CORE_DIR" checkout -q FETCH_HEAD
    for p in "$COMMON"/patches/*.patch; do
      [ -f "$p" ] && git -C "$CORE_DIR" apply "$p"
    done
  fi
  echo ">> Compiling the PS1 core (takes a minute the first time)"
  make -C "$CORE_DIR" -f Makefile.libretro -j"$JOBS" $CORE_MAKE CC="$CC" CXX="$CXX" AR="$AR" \
    STATIC_LINKING=1 HAVE_PHYSICAL_CDROM=0 TARGET=portsroom_core.a > "$COMMON/build/core-$PLAT.log" 2>&1 \
    || { tail -40 "$COMMON/build/core-$PLAT.log"; exit 1; }
fi

# 2. The frontend (video, sound, input, memory card, menu).
echo ">> Compiling the frontend"
$CC -c -O2 -Wall -Wextra -Wno-unused-parameter -include src/game.h \
  -I "$CORE_DIR/deps/libretro-common/include" -I "$COMMON/third_party/font8x8" $SDL_CFLAGS \
  "$COMMON/src/frontend.c" -o "$BUILD/main.o"

if [ "$LINUX" = 1 ]; then
  $CXX "$BUILD/main.o" "$CORE_LIB" -o "$BUILD/$GAME_ID" $SDL_LIBS
  rm -f "$BUILD"/*.o
  echo ">> Done: $BUILD/$GAME_ID"
  exit 0
fi

# 3. Icon and version info.
cat > "$BUILD/game.rc" <<RC
101 ICON "src/$GAME_ID.ico"
1 VERSIONINFO
FILEVERSION 1,0,0,0
PRODUCTVERSION 1,0,0,0
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "041604B0"
    BEGIN
      VALUE "FileDescription", "$GAME_NAME"
      VALUE "ProductName", "$GAME_NAME (PortsRoom)"
      VALUE "OriginalFilename", "$EXE_NAME"
      VALUE "FileVersion", "1.0.0"
      VALUE "ProductVersion", "1.0.0"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x0416, 1200
  END
END
RC
$WINDRES "$BUILD/game.rc" -O coff -o "$BUILD/game.res"

# 4. Link statically (no DLLs besides the ones every Windows has).
echo ">> Linking"
$CXX "$BUILD/main.o" "$CORE_LIB" "$BUILD/game.res" -o "$BUILD/game.exe" -static -static-libgcc -static-libstdc++ -mwindows $SDL_LIBS
$STRIP "$BUILD/game.exe"
rm -f "$BUILD"/*.o

# 5. Package: the .exe and the texts. No game data.
OUT="dist/$GAME_NAME"
rm -rf "$OUT" && mkdir -p "$OUT"
cp "$BUILD/game.exe" "$OUT/$EXE_NAME"
cp LEIA-ME.txt "$OUT/"
cp "$CORE_DIR/COPYING" "$OUT/LICENCA-pcsx_rearmed.txt"
(cd dist && rm -f "$GAME_NAME.zip" && zip -qr "$GAME_NAME.zip" "$GAME_NAME")
echo ">> Done: $OUT and dist/$GAME_NAME.zip"
