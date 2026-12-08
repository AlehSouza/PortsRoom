#!/usr/bin/env bash
# PortsRoom: cross-compiles the game for 64-bit Windows with MinGW-w64.
# Runs on Linux, WSL or CI. Produces "dist/$GAME_NAME/" and a .zip of it.
# No ROM or extracted asset is needed or bundled: each player extracts their own.
#
# Private single-file build (for your own use only, NEVER publish it):
#   ./build_windows.sh --private-with-assets path/to/zelda3_assets.dat
# links the assets extracted from YOUR ROM into one .exe at dist-private/.
# That .exe contains game data and must not go to the repo, the site or anyone else.
#
# Requirements (Ubuntu/Debian): sudo apt install mingw-w64 curl zip
set -euo pipefail

cd "$(dirname "$0")"

PRIVATE_ASSETS=""
if [ "${1:-}" = "--private-with-assets" ]; then
  PRIVATE_ASSETS="$(realpath "$2")"
  [ -f "$PRIVATE_ASSETS" ] || { echo "Assets file not found: $2"; exit 1; }
fi

SDL_VERSION="${SDL_VERSION:-2.30.10}"
CC="${CC:-x86_64-w64-mingw32-gcc}"
WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
STRIP="${STRIP:-x86_64-w64-mingw32-strip}"
GAME_NAME="The Legend of Zelda - A Link to the Past"  # Windows file names cannot contain ":"
EXE_NAME="$GAME_NAME.exe"
BUILD=build/win64
OUT="dist/$GAME_NAME"
SDL_DIR="build/SDL2-${SDL_VERSION}/x86_64-w64-mingw32"

mkdir -p "$BUILD" dist

# 1. SDL2 development package for MinGW (static linking, so no SDL2.dll is needed).
if [ ! -d "$SDL_DIR" ]; then
  echo ">> Downloading SDL2 ${SDL_VERSION} (mingw)"
  curl -sSL -o "build/sdl2.tar.gz" \
    "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL2-devel-${SDL_VERSION}-mingw.tar.gz"
  tar -xzf build/sdl2.tar.gz -C build
fi

CFLAGS="-O2 -I . -I${SDL_DIR}/include/SDL2 -Dmain=SDL_main -DSYSTEM_VOLUME_MIXER_AVAILABLE=0 -DPORTSROOM_EMBED_INI"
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

# Embedded data: default zelda3.ini (and, for private builds only, the assets).
$CC -c $CFLAGS src/portsroom_embed.S -o "$BUILD/portsroom_embed.o"
OBJS="$OBJS $BUILD/portsroom_embed.o"
if [ -n "$PRIVATE_ASSETS" ]; then
  $CC -c $CFLAGS -DZELDA3_EMBEDDED_ASSETS -DZELDA3_ASSETS_PATH="\"$PRIVATE_ASSETS\"" src/main.c -o "$BUILD/main_private.o"
  $CC -c $CFLAGS -DZELDA3_EMBEDDED_ASSETS -DZELDA3_ASSETS_PATH="\"$PRIVATE_ASSETS\"" src/portsroom_embed.S -o "$BUILD/portsroom_embed_private.o"
  OBJS="$(echo "$OBJS" | sed "s|$BUILD/src_main.o|$BUILD/main_private.o|; s|$BUILD/portsroom_embed.o|$BUILD/portsroom_embed_private.o|")"
fi

# 3. Icon resource (the upstream .rc uses Visual Studio paths, so use a minimal one).
cat > "$BUILD/zelda3.rc" <<'RC'
101 ICON "src/platform/win32/triforce.ico"
1 VERSIONINFO
FILEVERSION 1,0,0,0
PRODUCTVERSION 1,0,0,0
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "041604B0"
    BEGIN
      VALUE "FileDescription", "The Legend of Zelda: A Link to the Past"
      VALUE "ProductName", "The Legend of Zelda: A Link to the Past (PortsRoom)"
      VALUE "OriginalFilename", "The Legend of Zelda - A Link to the Past.exe"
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
$WINDRES "$BUILD/zelda3.rc" -O coff -o "$BUILD/zelda3.res"

# 4. Link statically.
echo ">> Linking"
$CC $OBJS "$BUILD/zelda3.res" -o "$BUILD/zelda3.exe" -static -mwindows \
  -L"${SDL_DIR}/lib" -lmingw32 -lSDL2main -lSDL2 -lm \
  -ldinput8 -ldxguid -ldxerr8 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
  -lshell32 -lsetupapi -lversion -luuid
$STRIP "$BUILD/zelda3.exe"

if [ -n "$PRIVATE_ASSETS" ]; then
  mkdir -p dist-private
  mv "$BUILD/zelda3.exe" "dist-private/$EXE_NAME"
  rm -f "$BUILD/main_private.o" "$BUILD/portsroom_embed_private.o"
  echo ">> PRIVATE build (contains game data, do not publish): dist-private/$EXE_NAME"
  exit 0
fi

# 5. Package: executable + config + asset extractor (Python scripts only, no game data).
rm -rf "$OUT"
mkdir -p "$OUT/assets" "$OUT/saves" "$OUT/other"
cp other/3x5_font.png "$OUT/other/"
cp "$BUILD/zelda3.exe" "$OUT/$EXE_NAME"
cp zelda3.ini "$OUT/$GAME_NAME.ini"
cp extract_assets.bat get_python_libs.bat requirements.txt LICENSE.txt "$OUT/"
cp assets/*.py assets/palette_usage.bin "$OUT/assets/"
cp -r assets/sprites "$OUT/assets/"
cp LEIA-ME.txt "$OUT/"
(cd dist && rm -f "$GAME_NAME.zip" && zip -qr "$GAME_NAME.zip" "$GAME_NAME")
echo ">> Done: $OUT and dist/$GAME_NAME.zip"
