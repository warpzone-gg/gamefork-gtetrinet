#!/usr/bin/env bash
# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# Builds, tests and packages one platform of a release into dist/, the same way in CI and on a
# developer machine. The version is the VERSION file; libwarpzone comes from the Warpzone
# platform's releases (tools/ci/libwarpzone.sh), so the game plays online on warpzone.gg.
#
#   tools/ci/build-release.sh linux     dist/gtetrinet-ng-linux-x86_64.tar.gz (+ install.sh,
#                                        launcher.py, Install-GTetrinet-NG.desktop)
#   tools/ci/build-release.sh windows   dist/gtetrinet-ng-windows-x86_64.zip (MinGW cross build)
#   tools/ci/build-release.sh macos     dist/gtetrinet-ng-macos-universal.tar.gz (on a Mac)
#   tools/ci/build-release.sh android   dist/gtetrinet-ng-android.apk ($ANDROID_KEYSTORE signs it)
#
# Downloads (pinned and checked) go to $GTN_DEPS (default .tools/).
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
PLATFORM=${1:?usage: tools/ci/build-release.sh linux|windows|macos|android}
VERSION=$(tr -d ' \n' < VERSION)
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "VERSION must be X.Y.Z" >&2; exit 1; }
grep -q "^## $VERSION " CHANGELOG.md || { echo "CHANGELOG.md has no '## $VERSION' section" >&2; exit 1; }
DEPS=${GTN_DEPS:-$ROOT/.tools}
OUT=$ROOT/dist
mkdir -p "$OUT" "$DEPS"
export GTN_NO_REPORT=1 SDL_AUDIODRIVER=dummy
JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)

fonts_licence() { cat third_party/fusion-pixel/OFL.txt third_party/fusion-pixel/LICENSES/*/* > "$1/fusion-pixel-font-license.txt"; }

linux() {
    local WZ B=build/rel-linux
    WZ=$(tools/ci/libwarpzone.sh x86_64-linux-gnu)
    rm -rf "$B"
    cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGTN_VERSION="$VERSION" -DGTN_FAULT_REPORTS=ON \
        '-DCMAKE_INSTALL_RPATH=$ORIGIN/../lib' -DGTN_WARPZONE_DIR="$WZ" >/dev/null
    cmake --build "$B"
    (cd "$B" && SDL_VIDEODRIVER=dummy ctest --output-on-failure -j"$JOBS")
    "$B/gtetrinet-ng" --version | grep -qx "gtetrinet-ng $VERSION"
    local STAGE=$ROOT/$B/stage/gtetrinet-ng
    mkdir -p "$STAGE/tools/linux" "$STAGE/artwork"
    SDL_VIDEODRIVER=dummy "$B/gtetrinet-ng" --window --demo 8 --frames 600 --art "$STAGE/artwork"
    python3 tools/linux/convert-artwork.py "$STAGE/artwork"
    cmake --install "$B" --prefix "$STAGE" >/dev/null
    bash tools/linux/bundle-linux.sh "$STAGE"
    cp tools/linux/launcher.py tools/linux/add-to-steam.py "$STAGE/tools/linux/"
    cp tools/linux/gtetrinet-ng.sh "$STAGE/"
    cp CHANGELOG.md COPYING README.md THIRD_PARTY.md "$STAGE/"
    fonts_licence "$STAGE"
    cp "$WZ/THIRD-PARTY-NOTICES.html" "$STAGE/warpzone-notices.html"; cp "$WZ/LICENSE-MIT" "$STAGE/warpzone-license.txt"
    for lic in libsdl2-2.0-0 libsamplerate0; do
        [ -f /usr/share/doc/$lic/copyright ] && cp /usr/share/doc/$lic/copyright "$STAGE/${lic%%-*}-license.txt"
    done
    echo "v$VERSION" > "$STAGE/VERSION"
    # Flat archive: Warpzone's descriptor runs bin/gtetrinet-ng relative to the install folder.
    tar -C "$STAGE" -czf "$OUT/gtetrinet-ng-linux-x86_64.tar.gz" .
    # The packaged copy outside the build tree: bundled SDL through the $ORIGIN rpath, and the
    # portable launcher script.
    local SMOKE=$ROOT/$B/smoke
    rm -rf "$SMOKE"; mkdir -p "$SMOKE"; tar -C "$SMOKE" -xzf "$OUT/gtetrinet-ng-linux-x86_64.tar.gz"
    ldd "$SMOKE/bin/gtetrinet-ng" | grep -q "libSDL2-2.0.so.0 => $SMOKE/bin/../lib/"
    "$SMOKE/bin/gtetrinet-ng" --version | grep -qx "gtetrinet-ng $VERSION"
    SDL_VIDEODRIVER=dummy "$SMOKE/bin/gtetrinet-ng" --window --demo 12 --frames 300 --screenshot "$B/package-smoke.bmp"
    test -s "$B/package-smoke.bmp"
    "$SMOKE/gtetrinet-ng.sh" --version | grep -qx "gtetrinet-ng $VERSION"
    rm -rf "$SMOKE"
    # The standalone installer (GitHub releases only; Warpzone installs the archive itself).
    sed "s/@TAG@/v$VERSION/g" tools/linux/install.sh > "$OUT/install.sh"
    cp tools/linux/launcher.py "$OUT/launcher.py"
    sed "s/@TAG@/v$VERSION/g" tools/linux/Install-GTetrinet-NG.desktop > "$OUT/Install-GTetrinet-NG.desktop"
    echo "Linux glibc needed: $(objdump -T "$B/gtetrinet-ng" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1)"
}

windows() {
    local WZ B=build/rel-windows
    WZ=$(tools/ci/libwarpzone.sh x86_64-windows-gnu)
    local SDL_VER=2.30.12 SDL_SHA=dddafbf0705a8cbe1f97c69680886ce147ed4d38f1d04e03523681298e081b0f
    local SDL_TGZ=$DEPS/dl/SDL2-devel-$SDL_VER-mingw.tar.gz SDL_DIR=$DEPS/SDL2-$SDL_VER/x86_64-w64-mingw32
    if [ ! -d "$SDL_DIR" ]; then
        mkdir -p "$DEPS/dl"
        [ -s "$SDL_TGZ" ] || curl -fsSL --retry 3 -o "$SDL_TGZ" \
            "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL2-devel-$SDL_VER-mingw.tar.gz"
        echo "$SDL_SHA  $SDL_TGZ" | sha256sum -c --quiet
        tar -C "$DEPS" -xzf "$SDL_TGZ"
    fi
    rm -rf "$B"
    cmake -S . -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release \
        -DGTN_VERSION="$VERSION" -DGTN_FAULT_REPORTS=ON -DBUILD_TESTING=OFF -DCMAKE_PREFIX_PATH="$SDL_DIR" \
        -DGTN_WARPZONE_DIR="$WZ" -DSDL2_DIR="$SDL_DIR/lib/cmake/SDL2" >/dev/null
    cmake --build "$B"
    local STAGE=$ROOT/$B/stage/gtetrinet-ng
    mkdir -p "$STAGE"
    cp "$B/gtetrinet-ng.exe" "$B/gtetrinet-ng-server.exe" "$SDL_DIR/bin/SDL2.dll" "$STAGE/"
    cp tools/windows/Play.cmd tools/windows/play.ps1 CHANGELOG.md COPYING README.md THIRD_PARTY.md "$STAGE/"
    fonts_licence "$STAGE"
    cp "$WZ/THIRD-PARTY-NOTICES.html" "$STAGE/warpzone-notices.html"; cp "$WZ/LICENSE-MIT" "$STAGE/warpzone-license.txt"
    cp "$DEPS/SDL2-$SDL_VER/LICENSE.txt" "$STAGE/SDL2-license.txt"
    echo "v$VERSION" > "$STAGE/VERSION"
    # Every DLL the programs import must be a Windows system DLL or the bundled SDL2.dll.
    for exe in "$STAGE"/*.exe "$STAGE/SDL2.dll"; do
        x86_64-w64-mingw32-objdump -p "$exe" | sed -n 's/^\tDLL Name: //p'
    done | sort -u | while read -r dll; do
        case "${dll,,}" in
            sdl2.dll|kernel32.dll|user32.dll|gdi32.dll|winmm.dll|imm32.dll|ole32.dll|oleaut32.dll|\
            version.dll|setupapi.dll|shell32.dll|advapi32.dll|ws2_32.dll|msvcrt.dll|api-ms-win-*) ;;
            bcrypt.dll|bcryptprimitives.dll|userenv.dll|ntdll.dll|dbghelp.dll|crypt32.dll|secur32.dll|ncrypt.dll|iphlpapi.dll) ;;  # libwarpzone
            *) echo "unexpected DLL import: $dll" >&2; exit 1 ;;
        esac
    done
    rm -f "$OUT/gtetrinet-ng-windows-x86_64.zip"
    (cd "$STAGE" && python3 -I -m zipfile -c "$OUT/gtetrinet-ng-windows-x86_64.zip" *)
}

macos() {
    local WZ SDL=$DEPS/sdl2-universal-2.30.12
    WZ=$(tools/ci/libwarpzone.sh universal-apple-darwin)
    [ -f "$SDL/lib/libSDL2-2.0.0.dylib" ] || bash tools/macos/build-sdl2.sh "$SDL"
    local M=$ROOT/build/rel-macos
    rm -rf "$M"
    bash tools/macos/package-macos.sh "$SDL" "$VERSION" ON "$M" "$WZ"
    mv "$M/gtetrinet-ng-macos-universal.tar.gz" "$OUT/"
}

android() {
    tools/android/build-apk.sh "$VERSION" "$OUT/gtetrinet-ng-android.apk" --fault-reports
    python3 -I - "$OUT/gtetrinet-ng-android.apk" <<'PY'
import sys, zipfile
names = zipfile.ZipFile(sys.argv[1]).namelist()
for need in ["classes.dex", "assets/CHANGELOG.md", "lib/arm64-v8a/libmain.so", "lib/arm64-v8a/libSDL2.so",
             "lib/armeabi-v7a/libmain.so", "lib/x86_64/libmain.so"]:
    assert need in names, need
PY
}

case $PLATFORM in
    linux | windows | macos | android) "$PLATFORM" ;;
    *) echo "unknown platform $PLATFORM" >&2; exit 1 ;;
esac
ls -la "$OUT"
