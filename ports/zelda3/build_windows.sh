#!/usr/bin/env bash
# PortsRoom: cross-compiles zelda3.exe for 64-bit Windows with MinGW-w64.
# Runs on Linux, WSL or CI. Produces dist/zelda3-windows-x64/ and a .zip of it.
# No ROM or extracted asset is needed or bundled: each player extracts their own.
#
# Requirements (Ubuntu/Debian): sudo apt install mingw-w64 curl zip
set -euo pipefail

cd "$(dirname "$0")"

SDL_VERSION="${SDL_VERSION:-2.30.10}"
CC="${CC:-x86_64-w64-mingw32-gcc}"
WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
STRIP="${STRIP:-x86_64-w64-mingw32-strip}"
BUILD=build/win64
OUT=dist/zelda3-windows-x64
SDL_DIR="build/SDL2-${SDL_VERSION}/x86_64-w64-mingw32"

mkdir -p "$BUILD" dist

# 1. SDL2 development package for MinGW (static linking, so no SDL2.dll is needed).
if [ ! -d "$SDL_DIR" ]; then
  echo ">> Downloading SDL2 ${SDL_VERSION} (mingw)"
  curl -sSL -o "build/sdl2.tar.gz" \
    "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL2-devel-${SDL_VERSION}-mingw.tar.gz"
  tar -xzf build/sdl2.tar.gz -C build
fi

CFLAGS="-O2 -I . -I${SDL_DIR}/include/SDL2 -Dmain=SDL_main -DSYSTEM_VOLUME_MIXER_AVAILABLE=0"
SRCS="$(ls src/*.c snes/*.c) third_party/gl_core/gl_core_3_1.c third_party/opus-1.3.1-stripped/opus_decoder_amalgam.c"

# 2. Compile (in parallel).
echo ">> Compiling"
OBJS=""
for f in $SRCS; do
  o="$BUILD/$(echo "${f%.c}" | tr '/' '_').o"
  OBJS="$OBJS $o"
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ]; then
    $CC -c $CFLAGS "$f" -o "$o" &
  fi
  while [ "$(jobs -rp | wc -l)" -ge "$(nproc)" ]; do wait -n; done
done
wait

# 3. Icon resource (the upstream .rc uses Visual Studio paths, so use a minimal one).
printf '101 ICON "src/platform/win32/triforce.ico"\n' > "$BUILD/zelda3.rc"
$WINDRES "$BUILD/zelda3.rc" -O coff -o "$BUILD/zelda3.res"

# 4. Link statically.
echo ">> Linking"
$CC $OBJS "$BUILD/zelda3.res" -o "$BUILD/zelda3.exe" -static -mwindows \
  -L"${SDL_DIR}/lib" -lmingw32 -lSDL2main -lSDL2 -lm \
  -ldinput8 -ldxguid -ldxerr8 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
  -lshell32 -lsetupapi -lversion -luuid
$STRIP "$BUILD/zelda3.exe"

# 5. Package: executable + config + asset extractor (Python scripts only, no game data).
rm -rf "$OUT"
mkdir -p "$OUT/assets" "$OUT/saves" "$OUT/other"
cp other/3x5_font.png "$OUT/other/"
cp "$BUILD/zelda3.exe" zelda3.ini extract_assets.bat get_python_libs.bat requirements.txt LICENSE.txt "$OUT/"
cp assets/*.py assets/palette_usage.bin "$OUT/assets/"
cp -r assets/sprites "$OUT/assets/"
cp LEIA-ME.txt "$OUT/"
(cd dist && rm -f zelda3-windows-x64.zip && zip -qr zelda3-windows-x64.zip zelda3-windows-x64)
echo ">> Done: $OUT and dist/zelda3-windows-x64.zip"
