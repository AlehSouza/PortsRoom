#!/usr/bin/env bash
# PortsRoom: macOS build of a PS1 port (called by build_game.sh --mac, same GAME_* variables).
# Universal .app (arm64 + x86_64, macOS 11+): SDL2 and the PCSX-ReARMed core are built per
# architecture (statically) and the two executables are joined with lipo. The core runs with the
# interpreter on macOS (the Makefile turns the dynarec off there), which is plenty for a PS1.
# Requirements: Xcode command line tools, cmake, git, curl.
set -euo pipefail
: "${GAME_DIR:?}" "${GAME_NAME:?}" "${GAME_ID:?}"
COMMON="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CORE_REPO=https://github.com/libretro/pcsx_rearmed.git
CORE_COMMIT="$(sed -n 's/^CORE_COMMIT=//p' "$COMMON/build_game.sh")"
SDL_VERSION="${SDL_VERSION:-2.30.10}"
export MACOSX_DEPLOYMENT_TARGET=11.0
JOBS="$(sysctl -n hw.ncpu)"
cd "$GAME_DIR"
B="$COMMON/build/mac"
mkdir -p "$B" build/mac

# SDL2 source, once.
if [ ! -d "$B/SDL2-$SDL_VERSION" ]; then
  echo ">> Downloading SDL2 $SDL_VERSION (source)"
  curl -sSL "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL2-$SDL_VERSION.tar.gz" | tar -xz -C "$B"
fi
# Core source, once.
if [ ! -d "$B/pcsx_rearmed/.git" ]; then
  echo ">> Downloading the PS1 core (pcsx_rearmed @ ${CORE_COMMIT:0:7})"
  mkdir -p "$B/pcsx_rearmed"
  git -C "$B/pcsx_rearmed" init -q
  git -C "$B/pcsx_rearmed" fetch -q --depth 1 "$CORE_REPO" "$CORE_COMMIT"
  git -C "$B/pcsx_rearmed" checkout -q FETCH_HEAD
fi

BINS=""
for ARCH in arm64 x86_64; do
  A="$B/$ARCH"
  mkdir -p "$A"
  if [ ! -f "$A/sdl/lib/libSDL2.a" ]; then
    echo ">> Compiling SDL2 ($ARCH)"
    cmake -S "$B/SDL2-$SDL_VERSION" -B "$A/sdl-build" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_OSX_ARCHITECTURES=$ARCH -DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET \
      -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DCMAKE_INSTALL_PREFIX="$A/sdl" > "$A/sdl.log" 2>&1
    cmake --build "$A/sdl-build" -j"$JOBS" >> "$A/sdl.log" 2>&1 || { tail -30 "$A/sdl.log"; exit 1; }
    cmake --install "$A/sdl-build" >> "$A/sdl.log" 2>&1
  fi
  if [ ! -f "$A/portsroom_core.a" ]; then
    echo ">> Compiling the PS1 core ($ARCH)"
    rm -rf "$A/core" && cp -R "$B/pcsx_rearmed" "$A/core"
    (cd "$A/core" && CFLAGS="-arch $ARCH -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET" \
      LDFLAGS="-arch $ARCH" make -f Makefile.libretro -j"$JOBS" platform=osx ARCH=$ARCH \
      STATIC_LINKING=1 HAVE_PHYSICAL_CDROM=0 TARGET=portsroom_core.a > "$A/core.log" 2>&1) \
      || { tail -40 "$A/core.log"; exit 1; }
    mv "$A/core/portsroom_core.a" "$A/portsroom_core.a"
  fi
  echo ">> Compiling the frontend ($ARCH)"
  clang -arch $ARCH -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET -O2 -Wall -Wno-unused-parameter \
    -include src/game.h -I "$B/pcsx_rearmed/deps/libretro-common/include" \
    -I "$COMMON/third_party/font8x8" -I "$A/sdl/include/SDL2" -D_THREAD_SAFE \
    "$COMMON/src/frontend.c" "$A/portsroom_core.a" "$A/sdl/lib/libSDL2.a" \
    -lm -liconv -framework Cocoa -framework IOKit -framework CoreAudio -framework AudioToolbox \
    -framework CoreVideo -framework Carbon -framework ForceFeedback -framework GameController \
    -framework CoreHaptics -framework Metal -framework QuartzCore -framework CoreFoundation \
    -Wl,-weak_framework,UniformTypeIdentifiers \
    -o "build/mac/$GAME_ID-$ARCH"
  BINS="$BINS build/mac/$GAME_ID-$ARCH"
done

# The .app bundle.
APP="dist-mac/$GAME_NAME.app"
rm -rf dist-mac && mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
lipo -create $BINS -output "$APP/Contents/MacOS/$GAME_ID"
ICONSET="build/mac/icon.iconset"
rm -rf "$ICONSET" && mkdir -p "$ICONSET"
cp "src/$GAME_ID.png" build/mac/icon.png
for s in 16 32 128 256 512; do
  sips -z $s $s build/mac/icon.png --out "$ICONSET/icon_${s}x${s}.png" > /dev/null
  sips -z $((s * 2)) $((s * 2)) build/mac/icon.png --out "$ICONSET/icon_${s}x${s}@2x.png" > /dev/null
done
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/$GAME_ID.icns"
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>$GAME_NAME</string>
  <key>CFBundleDisplayName</key><string>$GAME_NAME</string>
  <key>CFBundleExecutable</key><string>$GAME_ID</string>
  <key>CFBundleIdentifier</key><string>com.portsroom.$GAME_ID</string>
  <key>CFBundleIconFile</key><string>$GAME_ID</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>1.0.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>LSMinimumSystemVersion</key><string>$MACOSX_DEPLOYMENT_TARGET</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>LSApplicationCategoryType</key><string>public.app-category.games</string>
</dict>
</plist>
PLIST
# Ad-hoc signature (required for Apple Silicon; not notarized).
codesign --force --deep -s - "$APP"
cp LEIA-ME-MAC.txt "dist-mac/LEIA-ME.txt" 2>/dev/null || cp LEIA-ME.txt "dist-mac/"
cp "$B/pcsx_rearmed/COPYING" "dist-mac/LICENCA-pcsx_rearmed.txt"
rm -f "dist-mac/$GAME_NAME-macOS.zip"
(cd dist-mac && zip -qry "$GAME_NAME-macOS.zip" "$GAME_NAME.app" *.txt)
lipo -info "$APP/Contents/MacOS/$GAME_ID"
echo ">> Done: $APP and dist-mac/$GAME_NAME-macOS.zip"
