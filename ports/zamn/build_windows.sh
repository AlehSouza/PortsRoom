#!/usr/bin/env bash
# PortsRoom: builds "Zombies Ate My Neighbors.exe" for 64-bit Windows with MinGW-w64.
# Runs on Linux, WSL or CI. The public build has no game data: on first launch the .exe
# uses a ROM next to it or asks the player to pick their own.
#
# Private single-file build (for your own use only, NEVER publish it):
#   ./build_windows.sh --private-with-rom path/to/your.smc
# links YOUR ROM into dist-private/Zombies Ate My Neighbors.exe.
#
# Native Linux build for testing (needs libsdl2-dev): ./build_windows.sh --linux
#   then: build/linux/zamn --teste 2400 shot rom.smc   (headless run + screenshots)
#
# Requirements (Ubuntu/Debian): sudo apt install mingw-w64 curl zip
set -euo pipefail

PRIVATE_ROM=""
LINUX=0
while [ $# -gt 0 ]; do
  case "$1" in
    --private-with-rom)
      PRIVATE_ROM="$(realpath "$2")"
      [ -f "$PRIVATE_ROM" ] || { echo "ROM not found: $2"; exit 1; }
      shift 2;;
    --linux) LINUX=1; shift;;
    *) echo "Unknown option: $1"; exit 1;;
  esac
done

cd "$(dirname "$0")"
. ./core_sources.sh

GAME_NAME="Zombies Ate My Neighbors"
EXE_NAME="$GAME_NAME.exe"
SDL_VERSION="${SDL_VERSION:-2.30.10}"

if [ "$LINUX" = 1 ]; then
  CC=gcc; CXX=g++; BUILD=build/linux
  SDL_CFLAGS="$(sdl2-config --cflags)"; SDL_LIBS="$(sdl2-config --libs)"
else
  CC="${CC:-x86_64-w64-mingw32-gcc}"
  CXX="${CXX:-x86_64-w64-mingw32-g++}"
  WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
  STRIP="${STRIP:-x86_64-w64-mingw32-strip}"
  BUILD=build/win64
  SDL_DIR="build/SDL2-${SDL_VERSION}/x86_64-w64-mingw32"
  # SDL2 development package for MinGW (linked statically, so no SDL2.dll is needed).
  if [ ! -d "$SDL_DIR" ]; then
    echo ">> Downloading SDL2 ${SDL_VERSION} (mingw)"
    mkdir -p build
    curl -sSL -o build/sdl2.tar.gz \
      "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL2-devel-${SDL_VERSION}-mingw.tar.gz"
    tar -xzf build/sdl2.tar.gz -C build
  fi
  SDL_CFLAGS="-I${SDL_DIR}/include/SDL2 -Dmain=SDL_main"
  SDL_LIBS="-L${SDL_DIR}/lib -lmingw32 -lSDL2main -lSDL2 -lm -ldinput8 -ldxguid -ldxerr8 -luser32
    -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 -lsetupapi -lversion -luuid -lcomdlg32"
fi
mkdir -p "$BUILD"

# 1. The snes9x core (compiled once, then cached).
echo ">> Compiling the SNES core"
OBJS=""
compile() {  # compiler, source, extra flags
  local o="$BUILD/$(echo "${2%.*}" | tr '/' '_').o"
  OBJS="$OBJS $o"
  if [ ! -f "$o" ] || [ "$2" -nt "$o" ]; then
    $1 -c $CORE_FLAGS $3 "$2" -o "$o" &
  fi
  while [ "$(jobs -rp | wc -l)" -ge "$(nproc)" ]; do wait -n; done
}
for f in $CORE_C; do compile "$CC" "$f" ""; done
for f in $CORE_CXX; do compile "$CXX" "$f" "-std=c++14"; done
wait

# 2. The frontend (menu, video, sound, input). Always rebuilt: it depends on the flavour.
echo ">> Compiling the frontend"
FRONT_FLAGS="-O2 -Wall -Wextra -Wno-unused-parameter -I $S9X/libretro -I third_party/font8x8 $SDL_CFLAGS"
if [ -n "$PRIVATE_ROM" ]; then
  FRONT_FLAGS="$FRONT_FLAGS -DPORTSROOM_EMBED_ROM"
  $CC -c -DPORTSROOM_ROM_PATH="\"$PRIVATE_ROM\"" src/portsroom_embed.S -o "$BUILD/embed_rom.o"
  OBJS="$OBJS $BUILD/embed_rom.o"
fi
$CC -c $FRONT_FLAGS src/main.c -o "$BUILD/main.o"
OBJS="$OBJS $BUILD/main.o"

if [ "$LINUX" = 1 ]; then
  $CXX $OBJS -o "$BUILD/zamn" $SDL_LIBS -lm
  rm -f "$BUILD/main.o" "$BUILD/embed_rom.o"
  echo ">> Done: $BUILD/zamn"
  exit 0
fi

# 3. Icon and version info.
cat > "$BUILD/zamn.rc" <<'RC'
101 ICON "src/zamn.ico"
1 VERSIONINFO
FILEVERSION 1,0,0,0
PRODUCTVERSION 1,0,0,0
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "041604B0"
    BEGIN
      VALUE "FileDescription", "Zombies Ate My Neighbors"
      VALUE "ProductName", "Zombies Ate My Neighbors (PortsRoom)"
      VALUE "OriginalFilename", "Zombies Ate My Neighbors.exe"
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
$WINDRES "$BUILD/zamn.rc" -O coff -o "$BUILD/zamn.res"

# 4. Link statically (no DLLs at all).
echo ">> Linking"
$CXX $OBJS "$BUILD/zamn.res" -o "$BUILD/zamn.exe" -static -static-libgcc -static-libstdc++ -mwindows $SDL_LIBS
$STRIP "$BUILD/zamn.exe"
rm -f "$BUILD/main.o" "$BUILD/embed_rom.o"

if [ -n "$PRIVATE_ROM" ]; then
  mkdir -p dist-private
  mv "$BUILD/zamn.exe" "dist-private/$EXE_NAME"
  echo ">> PRIVATE build (contains the game, do not publish): dist-private/$EXE_NAME"
  exit 0
fi

# 5. Public package: just the .exe and the texts. No game data.
OUT="dist/$GAME_NAME"
rm -rf "$OUT" && mkdir -p "$OUT"
cp "$BUILD/zamn.exe" "$OUT/$EXE_NAME"
cp LEIA-ME.txt "$OUT/"
cp "$S9X/LICENSE" "$OUT/LICENCA-snes9x.txt"
(cd dist && rm -f "$GAME_NAME.zip" && zip -qr "$GAME_NAME.zip" "$GAME_NAME")
echo ">> Done: $OUT and dist/$GAME_NAME.zip"
