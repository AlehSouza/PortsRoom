#!/usr/bin/env bash
# PortsRoom: shared build for Nintendo 64 ports with the embedded mupen64plus-next core.
# Called by each game's build_windows.sh, which sets GAME_DIR (absolute), GAME_NAME (exe/window
# name) and GAME_ID (short id, used for the Linux test binary). The game folder holds
# src/game.h (GAME_* settings), src/<GAME_ID>.ico and LEIA-ME.txt.
#
# The core (libretro/mupen64plus-libretro-nx, GPLv2, GLideN64 renderer) is downloaded at a pinned
# commit, patched with patches/*.patch and compiled once per platform into ports/n64-common/build/.
#
# Public build: GAME_DIR/dist/<GAME_NAME>.zip, no game data (the .exe asks for the ROM).
# Private single-file build (for your own use only, NEVER publish it):
#   build_windows.sh --private-with-rom path/to/your.z64  ->  dist-private/<GAME_NAME>.exe
#   (needs python3; the ROM is packed as .xz by tools/preparar_rom_privada.py)
# Native Linux build for testing (needs libsdl2-dev, libgl-dev, nasm): build_windows.sh --linux
# Widescreen ROM hacks (16:9 picture): add --wide to any of the builds above.
#   then, with an X display (Xvfb works): build/linux/<GAME_ID> --teste 1200 shot rom.z64
#
# Requirements (Ubuntu/Debian): sudo apt install mingw-w64 nasm git curl zip
set -euo pipefail
: "${GAME_DIR:?}" "${GAME_NAME:?}" "${GAME_ID:?}"
COMMON="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CORE_REPO=https://github.com/libretro/mupen64plus-libretro-nx.git
CORE_COMMIT=8623e490a8773fcb6c10f424cebbdb0ac44e88ea

PRIVATE_ROM=""
LINUX=0
WIDE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --private-with-rom)
      PRIVATE_ROM="$(realpath "$2")"
      [ -f "$PRIVATE_ROM" ] || { echo "ROM not found: $2"; exit 1; }
      shift 2;;
    --linux) LINUX=1; shift;;
    --wide) WIDE=1; shift;;  # widescreen ROM hack: render and show 16:9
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
  SDL_CFLAGS="$(sdl2-config --cflags)"; SDL_LIBS="$(sdl2-config --libs) -lGL -lpthread -ldl -lz -lm"
else
  CC="${CC:-x86_64-w64-mingw32-gcc}"
  CXX="${CXX:-x86_64-w64-mingw32-g++}"
  AR="${AR:-x86_64-w64-mingw32-ar}"
  WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
  STRIP="${STRIP:-x86_64-w64-mingw32-strip}"
  PLAT=win64
  CORE_MAKE="platform=win MSYSTEM=MINGW64"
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
  SDL_LIBS="-L${SDL_DIR}/lib -lmingw32 -lSDL2main -lSDL2 -lopengl32 -lm -ldinput8 -ldxguid -ldxerr8
    -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 -lsetupapi -lversion -luuid
    -lcomdlg32 -lws2_32 -Wl,-Bstatic -lpthread"
fi
BUILD=build/$PLAT
mkdir -p "$BUILD"

# 1. The N64 core: pinned source + our patches, compiled once per platform and cached.
CORE_DIR="$COMMON/build/$PLAT/mupen64plus-libretro-nx"
CORE_LIB="$CORE_DIR/portsroom_core.a"
if [ ! -f "$CORE_LIB" ]; then
  if [ ! -d "$CORE_DIR/.git" ]; then
    echo ">> Downloading the N64 core (mupen64plus-libretro-nx @ ${CORE_COMMIT:0:7})"
    mkdir -p "$CORE_DIR"
    git -C "$CORE_DIR" init -q
    git -C "$CORE_DIR" fetch -q --depth 1 "$CORE_REPO" "$CORE_COMMIT"
    git -C "$CORE_DIR" checkout -q FETCH_HEAD
    for p in "$COMMON"/patches/*.patch; do
      git -C "$CORE_DIR" apply "$p"
    done
  fi
  echo ">> Compiling the N64 core (takes a while the first time)"
  make -C "$CORE_DIR" -j"$JOBS" $CORE_MAKE CC="$CC" CXX="$CXX" AR="$AR" STATIC_LINKING=1 \
    HAVE_PARALLEL_RDP=0 HAVE_PARALLEL_RSP=0 HAVE_THR_AL=0 LLE=0 > "$COMMON/build/core-$PLAT.log" 2>&1 \
    || { tail -40 "$COMMON/build/core-$PLAT.log"; exit 1; }
  mv "$CORE_DIR"/mupen64plus_next_libretro.* "$CORE_LIB"
fi

# 2. The frontend (video, sound, input, saves).
echo ">> Compiling the frontend"
FRONT_FLAGS="-O2 -Wall -Wextra -Wno-unused-parameter -include src/game.h
  -I $CORE_DIR/libretro-common/include -I $COMMON/third_party/font8x8 $SDL_CFLAGS"
OBJS=""
if [ -n "$PRIVATE_ROM" ]; then
  # The ROM goes in as .xz (decompressed Yaz0 files first), so the .exe stays small.
  XZ="$COMMON/third_party/xz-embedded"
  python3 -I "$COMMON/tools/preparar_rom_privada.py" "$PRIVATE_ROM" "$BUILD/rom.xz"
  FRONT_FLAGS="$FRONT_FLAGS -DPORTSROOM_EMBED_ROM -I $XZ"
  $CC -c -DPORTSROOM_ROM_PATH="\"$GAME_DIR/$BUILD/rom.xz\"" "$COMMON/src/portsroom_embed.S" -o "$BUILD/embed_rom.o"
  OBJS="$BUILD/embed_rom.o"
  for f in xz_crc32 xz_dec_lzma2 xz_dec_stream; do
    $CC -O2 -c -I "$XZ" "$XZ/$f.c" -o "$BUILD/$f.o"
    OBJS="$OBJS $BUILD/$f.o"
  done
fi
# Our own translation of the game text, when the game has one (traducao/*.json).
if ls "$GAME_DIR"/traducao/*.json > /dev/null 2>&1; then
  python3 -I "$COMMON/tools/gerar_texto.py" "$GAME_DIR/traducao" "$BUILD/texto.bin"
  FRONT_FLAGS="$FRONT_FLAGS -DPORTSROOM_TEXTO"
  $CC -c -DPORTSROOM_TEXTO_PATH="\"$GAME_DIR/$BUILD/texto.bin\"" "$COMMON/src/portsroom_texto.S" -o "$BUILD/texto.o"
  OBJS="$OBJS $BUILD/texto.o"
fi
if [ "$WIDE" = 1 ]; then
  FRONT_FLAGS="$FRONT_FLAGS -DPORTSROOM_WIDE"
fi
$CC -c $FRONT_FLAGS "$COMMON/src/frontend.c" -o "$BUILD/main.o"
OBJS="$OBJS $BUILD/main.o"

if [ "$LINUX" = 1 ]; then
  $CXX $OBJS "$CORE_LIB" -o "$BUILD/$GAME_ID" $SDL_LIBS
  rm -f "$BUILD"/*.o "$BUILD/rom.xz" "$BUILD/texto.bin"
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
$CXX $OBJS "$CORE_LIB" "$BUILD/game.res" -o "$BUILD/game.exe" -static -static-libgcc -static-libstdc++ -mwindows $SDL_LIBS
$STRIP "$BUILD/game.exe"
rm -f "$BUILD"/*.o "$BUILD/rom.xz" "$BUILD/texto.bin"

if [ -n "$PRIVATE_ROM" ]; then
  mkdir -p dist-private
  mv "$BUILD/game.exe" "dist-private/$EXE_NAME"
  echo ">> PRIVATE build (contains the game, do not publish): dist-private/$EXE_NAME"
  exit 0
fi

# 5. Public package: just the .exe and the texts. No game data.
OUT="dist/$GAME_NAME"
rm -rf "$OUT" && mkdir -p "$OUT"
cp "$BUILD/game.exe" "$OUT/$EXE_NAME"
cp LEIA-ME.txt "$OUT/"
cp "$CORE_DIR/LICENSE" "$OUT/LICENCA-mupen64plus.txt"
(cd dist && rm -f "$GAME_NAME.zip" && zip -qr "$GAME_NAME.zip" "$GAME_NAME")
echo ">> Done: $OUT and dist/$GAME_NAME.zip"
