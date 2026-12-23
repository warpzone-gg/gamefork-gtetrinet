#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The whole macOS release path, shared by CI and the release workflow: universal Release
# build against the pinned SDL2, CTest, the .app, start checks of both architectures from
# inside the bundle, and the archive a player downloads (gtetrinet-ng-macos-universal.tar.gz).
# Usage: package-macos.sh SDL_PREFIX VERSION FAULT_REPORTS(ON|OFF) OUT_DIR [LIBWARPZONE_DIR]
set -euo pipefail

SDL=$1 VERSION=$2 FAULTS=$3 OUT=$4 WZ=${5:-}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD="$ROOT/build-macos"
APP="$OUT/GTetrinet NG.app"
export MACOSX_DEPLOYMENT_TARGET=11.0 GTN_NO_REPORT=1

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$SDL" \
  -DCMAKE_OSX_ARCHITECTURES='arm64;x86_64' -DGTN_VERSION="$VERSION" -DGTN_FAULT_REPORTS="$FAULTS" \
  -DGTN_WARPZONE_DIR="$WZ"
cmake --build "$BUILD" --parallel 3
ctest --test-dir "$BUILD" --output-on-failure

mkdir -p "$OUT"
art=$(mktemp -d)
SDL_VIDEODRIVER=dummy "$BUILD/gtetrinet-ng" --window --demo 8 --frames 120 --art "$art"
# sips cannot read SDL's 32-bit BMP; the Linux release converts with Pillow as well.
python3 -m venv "$art/venv"
"$art/venv/bin/pip" install --quiet 'pillow==11.3.0'
"$art/venv/bin/python" "$ROOT/tools/linux/convert-artwork.py" "$art"
cp "$art/steam_icon.png" "$art/icon.png"
bash "$ROOT/tools/macos/bundle-macos.sh" "$BUILD" "$SDL" "$APP" "$VERSION" "$art/icon.png"
if [ -n "$WZ" ]; then
  cp "$WZ/THIRD-PARTY-NOTICES.html" "$APP/Contents/Resources/warpzone-notices.html"
  cp "$WZ/LICENSE-MIT" "$APP/Contents/Resources/warpzone-license.txt"
  codesign --force --sign - "$APP"
fi

# Started from inside the bundle, so only @rpath and the bundled SDL can satisfy the loader.
# The native slice first; the x86_64 one also under Rosetta on an Apple Silicon runner.
bin="$APP/Contents/MacOS/gtetrinet-ng"
"$bin" --version | grep -qx "gtetrinet-ng $VERSION"
DYLD_PRINT_LIBRARIES=1 SDL_VIDEODRIVER=dummy "$bin" --window --demo 8 --frames 600 --screenshot "$OUT/smoke-native.bmp" 2> "$OUT/dyld.log"
grep libSDL2 "$OUT/dyld.log"
grep -q "Contents/MacOS/../Frameworks/libSDL2-2.0.0.dylib\|Contents/Frameworks/libSDL2-2.0.0.dylib" "$OUT/dyld.log"
test -s "$OUT/smoke-native.bmp"
if arch -x86_64 /usr/bin/true 2>/dev/null; then
  arch -x86_64 "$bin" --version | grep -qx "gtetrinet-ng $VERSION"
  SDL_VIDEODRIVER=dummy arch -x86_64 "$bin" --window --demo 8 --frames 600 --screenshot "$OUT/smoke-x86_64.bmp"
  test -s "$OUT/smoke-x86_64.bmp"
else
  echo "package-macos: no Rosetta on this runner, x86_64 slice not started" >&2
  exit 1
fi
# A real Cocoa window and the Metal/OpenGL renderer, as a player gets it.
"$bin" --window --demo 8 --frames 300 --screenshot "$OUT/smoke-cocoa.bmp"
test -s "$OUT/smoke-cocoa.bmp"
server="$APP/Contents/MacOS/gtetrinet-ng-server"
"$server" --port 31457 --local --quiet &
pid=$!
sleep 1
"$server" --query 127.0.0.1:31457
kill "$pid"

tar -C "$OUT" -czf "$OUT/gtetrinet-ng-macos-universal.tar.gz" "GTetrinet NG.app"
# The download must still verify after a round trip through the archive.
check=$(mktemp -d)
tar -C "$check" -xzf "$OUT/gtetrinet-ng-macos-universal.tar.gz"
codesign --verify --deep --strict "$check/GTetrinet NG.app"
"$check/GTetrinet NG.app/Contents/MacOS/gtetrinet-ng" --version
