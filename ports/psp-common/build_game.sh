#!/usr/bin/env bash
# PortsRoom: shared build for PlayStation Portable ports with the embedded PPSSPP core.
# Called by each game's build_windows.sh, which sets GAME_DIR (absolute), GAME_NAME (exe/window
# name) and GAME_ID (short id, used for the icon and the Linux test binary). The game folder holds
# src/game.h (GAME_* settings), src/<GAME_ID>.ico and LEIA-ME.txt.
#
# The core (hrydgard/ppsspp, GPLv2+, libretro build) is downloaded at a pinned tag, patched with
# patches/*.patch and compiled once per platform into ports/psp-common/build/ (20-40 minutes the
# first time). On Windows its FFmpeg (videos of the games) is compiled here with MinGW too.
#
# The .exe never carries the UMD image (1-2 GB): it finds the .iso next to it or asks for it.
# It does carry the PPSSPP data files (fonts, compat.ini...), unpacked into sistema/ on first start.
#   ./build_windows.sh            -> dist/<GAME_NAME>.zip (exe + LEIA-ME + licence)
#   ./build_windows.sh --linux    -> build/linux/<GAME_ID> for testing (needs libsdl2-dev, libgl-dev)
#       then, with an X display (Xvfb works): build/linux/<GAME_ID> --teste 1200 shot game.iso
#
# Requirements (Ubuntu/Debian): sudo apt install mingw-w64 git curl zip python3 make
set -euo pipefail
: "${GAME_DIR:?}" "${GAME_NAME:?}" "${GAME_ID:?}"
COMMON="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CORE_REPO=https://github.com/hrydgard/ppsspp.git
CORE_TAG=v1.19.3
# Submodules the libretro build does not need (tests, other platforms, the PPSSPP app).
SKIP_SUBMODULES="pspautotests dx9sdk SDL/macOS ios/MoltenVK assets/debugger ext/discord-rpc ext/native/tools/prebuilt"

LINUX=0
while [ $# -gt 0 ]; do
  case "$1" in
    --linux) LINUX=1; shift;;
    *) echo "Unknown option: $1"; exit 1;;
  esac
done

cd "$GAME_DIR"
EXE_NAME="$GAME_NAME.exe"
SDL_VERSION="${SDL_VERSION:-2.30.10}"
JOBS="$(nproc)"
XZ="$COMMON/../n64-common/third_party/xz-embedded"
FONT="$COMMON/../n64-common/third_party/font8x8"

if [ "$LINUX" = 1 ]; then
  CC=gcc; CXX=g++; AR=ar; PLAT=linux
else
  CC="${CC:-x86_64-w64-mingw32-gcc}"
  CXX="${CXX:-x86_64-w64-mingw32-g++}"
  AR="${AR:-x86_64-w64-mingw32-ar}"
  WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
  PLAT=win64
fi
BUILD=build/$PLAT
mkdir -p "$BUILD" "$COMMON/build/$PLAT"
CORE_DIR="$COMMON/build/$PLAT/ppsspp"
CORE_LIB="$CORE_DIR/libretro/portsroom_core.a"

# 1. Core source: pinned tag + our patches.
if [ ! -f "$CORE_DIR/.portsroom-ok" ]; then
  echo ">> Downloading PPSSPP ${CORE_TAG} (the PSP core, ~2 GB with its submodules)"
  rm -rf "$CORE_DIR"
  git clone -q --depth 1 -b "$CORE_TAG" "$CORE_REPO" "$CORE_DIR"
  subs=$(git -C "$CORE_DIR" config -f .gitmodules --get-regexp '\.path$' | awk '{print $2}')
  for s in $subs; do
    case " $SKIP_SUBMODULES " in *" $s "*) continue;; esac
    git -C "$CORE_DIR" submodule update -q --init --recursive --depth 1 "$s"
  done
  for p in "$COMMON"/patches/*.patch; do
    git -C "$CORE_DIR" apply "$p"
  done
  touch "$CORE_DIR/.portsroom-ok"
fi

# 2. Windows only: FFmpeg (the prebuilt one in the PPSSPP tree is for MSVC), zlib, and a few
#    headers MinGW spells in lower case.
if [ "$LINUX" = 0 ]; then
  SDL_DIR="$COMMON/build/SDL2-${SDL_VERSION}/x86_64-w64-mingw32"
  if [ ! -d "$SDL_DIR" ]; then
    echo ">> Downloading SDL2 ${SDL_VERSION} (mingw)"
    curl -sSL -o "$COMMON/build/sdl2.tar.gz" \
      "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL2-devel-${SDL_VERSION}-mingw.tar.gz"
    tar -xzf "$COMMON/build/sdl2.tar.gz" -C "$COMMON/build"
  fi
  FF="$COMMON/build/win64/ffmpeg"
  if [ ! -f "$FF/lib/libavcodec.a" ]; then
    echo ">> Compiling FFmpeg for MinGW (a few minutes)"
    rm -rf "$COMMON/build/win64/ffmpeg-obj" && mkdir -p "$COMMON/build/win64/ffmpeg-obj"
    (cd "$COMMON/build/win64/ffmpeg-obj" && "$CORE_DIR/ffmpeg/configure" --prefix="$FF" \
      --enable-cross-compile --cross-prefix=x86_64-w64-mingw32- --target-os=mingw32 --arch=x86_64 \
      --disable-shared --enable-static --disable-zlib --disable-iconv --disable-lzma --disable-bzlib \
      --disable-yasm --disable-w32threads --disable-pthreads --disable-everything --disable-avdevice \
      --disable-filters --disable-programs --disable-network --disable-avfilter --disable-postproc \
      --disable-encoders --disable-doc --disable-ffplay --disable-ffprobe --disable-ffserver --disable-ffmpeg \
      --enable-decoder=h264,mpeg4,h263,h263p,mpeg2video,mjpeg,mjpegb,aac,aac_latm,atrac3,atrac3p,mp3,pcm_s16le,pcm_s8 \
      --enable-demuxer=h264,h263,m4v,mpegps,mpegvideo,avi,mp3,aac,pmp,oma,pcm_s16le,pcm_s8,wav \
      --enable-parser=h264,mpeg4video,mpegvideo,aac,aac_latm,mpegaudio --enable-protocol=file \
      --extra-cflags="-D__STDC_CONSTANT_MACROS -O3" && make -j"$JOBS" && make install) \
      > "$COMMON/build/ffmpeg-win64.log" 2>&1 || { tail -40 "$COMMON/build/ffmpeg-win64.log"; exit 1; }
  fi
  SHIM="$COMMON/build/win64/include-mingw"
  mkdir -p "$SHIM"
  for h in Windows D3Dcompiler D3Dcommon Winsock2 WindowsX WS2tcpip ShlObj AclAPI; do
    echo "#include <$(echo $h | tr A-Z a-z).h>" > "$SHIM/$h.h"
  done
  if [ ! -f "$COMMON/build/win64/libz.a" ]; then
    mkdir -p "$COMMON/build/win64/zlib-obj"
    for f in "$CORE_DIR"/ext/zlib/*.c; do
      $CC -O2 -c "$f" -o "$COMMON/build/win64/zlib-obj/$(basename "${f%.c}").o"
    done
    $AR rcs "$COMMON/build/win64/libz.a" "$COMMON/build/win64/zlib-obj"/*.o
  fi
fi

# 3. The core itself, as a static library.
if [ ! -f "$CORE_LIB" ]; then
  echo ">> Compiling the PSP core (PPSSPP; 20-40 minutes the first time)"
  if [ "$LINUX" = 1 ]; then
    make -C "$CORE_DIR/libretro" -j"$JOBS" platform=unix STATIC_LINKING=1 TARGET=portsroom_core.a \
      > "$COMMON/build/core-$PLAT.log" 2>&1 || { grep -m20 -A3 "error" "$COMMON/build/core-$PLAT.log"; exit 1; }
  else
    # MinGW lacks a few Winsock option numbers (values from the Windows SDK).
    make -C "$CORE_DIR/libretro" -j"$JOBS" platform=win PORTSROOM_MINGW=1 TARGET_ARCH=x86_64 \
      STATIC_LINKING=1 TARGET=portsroom_core.a CC="$CC" CXX="$CXX" AR="$AR" AS="$CC" \
      "FFMPEGINCFLAGS=-I$FF/include -I$SHIM -DTCP_MAXSEG=4 -DTCP_KEEPALIVE=3 -DTCP_KEEPINTVL=17 -DTCP_KEEPCNT=16" \
      > "$COMMON/build/core-$PLAT.log" 2>&1 || { grep -m20 -A3 "error" "$COMMON/build/core-$PLAT.log"; exit 1; }
  fi
fi

# miniupnp's minixmlvalid.o is a test program with its own main(): on Windows (where SDL renames
# ours to SDL_main) the linker would pick it as the program's main and the .exe would just exit.
$AR d "$CORE_LIB" minixmlvalid.o 2>/dev/null || true

# 4. PPSSPP's data files, packed into the .exe.
VERSAO="${CORE_TAG}-1"
python3 -I "$COMMON/tools/empacotar_sistema.py" "$CORE_DIR/assets" "$BUILD/sistema.xz"

# 5. The frontend (video, sound, input, menu).
echo ">> Compiling the frontend"
FRONT_FLAGS="-O2 -Wall -Wextra -Wno-unused-parameter -include src/game.h -I $CORE_DIR/libretro
  -I $FONT -I $XZ -DPORTSROOM_SISTEMA_VERSAO=\"$VERSAO\""
OBJS=""
$CC -c -DPORTSROOM_SISTEMA_PATH="\"$GAME_DIR/$BUILD/sistema.xz\"" "$COMMON/src/portsroom_sistema.S" -o "$BUILD/sistema.o"
OBJS="$BUILD/sistema.o"
for f in xz_crc32 xz_dec_lzma2 xz_dec_stream; do
  $CC -O2 -c -I "$XZ" "$XZ/$f.c" -o "$BUILD/$f.o"
  OBJS="$OBJS $BUILD/$f.o"
done

if [ "$LINUX" = 1 ]; then
  FFL="$CORE_DIR/ffmpeg/linux/x86_64/lib"
  $CC -c $FRONT_FLAGS $(sdl2-config --cflags) "$COMMON/src/frontend.c" -o "$BUILD/main.o"
  $CXX "$BUILD/main.o" $OBJS "$CORE_LIB" -o "$BUILD/$GAME_ID" $(sdl2-config --libs) \
    -L"$FFL" -lavformat -lavcodec -lswresample -lswscale -lavutil -lGL -lz -lpthread -ldl -lm
  rm -f "$BUILD"/*.o "$BUILD/sistema.xz"
  echo ">> Done: $BUILD/$GAME_ID"
  exit 0
fi

$CC -c $FRONT_FLAGS -I"$SDL_DIR/include/SDL2" -Dmain=SDL_main "$COMMON/src/frontend.c" -o "$BUILD/main.o"

# 6. Icon and version info.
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

# 7. Link statically (no DLLs besides the ones every Windows has).
echo ">> Linking"
$CXX "$BUILD/main.o" $OBJS "$CORE_LIB" "$BUILD/game.res" -o "$BUILD/game-simbolos.exe" -Wl,--stack,16777216 \
  -static -static-libgcc -static-libstdc++ -mwindows \
  -L"$SDL_DIR/lib" -lmingw32 -lSDL2main -lSDL2 \
  -L"$FF/lib" -lavformat -lavcodec -lswresample -lswscale -lavutil -L"$COMMON/build/win64" -lz \
  -lopengl32 -lm -ldinput8 -ldxguid -ldxerr8 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
  -lshell32 -lsetupapi -lversion -luuid -lcomdlg32 -lws2_32 -lwsock32 -liphlpapi -ld3d9 -ld3d11 \
  -ldxgi -lshlwapi -lbcrypt -Wl,-Bstatic -lpthread
${STRIP:-x86_64-w64-mingw32-strip} -o "$BUILD/game.exe" "$BUILD/game-simbolos.exe"  # the unstripped one maps crash addresses
rm -f "$BUILD"/*.o "$BUILD/sistema.xz"

# 8. Package: the .exe and the texts. No game data.
OUT="dist/$GAME_NAME"
rm -rf "$OUT" && mkdir -p "$OUT"
cp "$BUILD/game.exe" "$OUT/$EXE_NAME"
cp LEIA-ME.txt "$OUT/"
cp "$CORE_DIR/LICENSE.TXT" "$OUT/LICENCA-PPSSPP.txt"
(cd dist && rm -f "$GAME_NAME.zip" && zip -qr "$GAME_NAME.zip" "$GAME_NAME")
echo ">> Done: $OUT and dist/$GAME_NAME.zip"
