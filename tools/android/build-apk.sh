#!/usr/bin/env bash
# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# Builds the Android APK without Gradle: SDL2 and the game (with libwarpzone) with the NDK
# (arm64-v8a, armeabi-v7a, x86_64), SDL's Java glue plus GameActivity with javac/d8, packaged with aapt2, aligned for
# 16 KB pages and signed with this project's own key.
#
#   tools/android/build-apk.sh X.Y.Z OUT.apk [--fault-reports]
#
# The launcher icon is tools/android/res (an adaptive icon: a white T piece on blue; a PNG of it for
# Android 5-7).
#
# The toolchain comes from tools/android/fetch.sh (.toolchain/android), libwarpzone for each ABI
# from tools/ci/libwarpzone.sh. Release builds are signed with the key in $ANDROID_KEYSTORE
# (alias gtetrinetng, password in $ANDROID_KEYSTORE_PASSWORD; Android installs updates only with
# the same key); without it a throwaway key in build/android signs a test build. versionCode = X*10000 + Y*100 + Z. With --fault-reports the game sends anonymous fault
# reports to Warpzone (release builds).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VERSION=${1:?version}; OUT=${2:?out apk}; FAULTS=OFF; [ "${3:-}" = --fault-reports ] && FAULTS=ON
[[ "$VERSION" =~ ^([0-9]+)\.([0-9]+)\.([0-9]+)$ ]] || { echo "version must be X.Y.Z" >&2; exit 1; }
CODE=$((BASH_REMATCH[1] * 10000 + BASH_REMATCH[2] * 100 + BASH_REMATCH[3]))
T=$ROOT/.toolchain/android
[ -e "$T/sdl/.done" ] || "$ROOT/tools/android/fetch.sh"
export JAVA_HOME=$(echo "$T"/jdk/jdk-17*)
export PATH=$JAVA_HOME/bin:$PATH
NDK=$(echo "$T"/ndk/android-ndk-*)
BT=$(echo "$T"/build-tools/android-*)
JAR=$(echo "$T"/platform/android-*)/android.jar
SDL=$(echo "$T"/sdl/SDL2-*)
B=$ROOT/build/android
rm -rf "$B/apk" "$B/classes" "$B/gen" "$B/res"; mkdir -p "$B/apk/lib" "$B/classes" "$B/gen/gg/warpzone/gtetrinetng" "$B/res"

for ABI in arm64-v8a armeabi-v7a x86_64; do
  case $ABI in arm64-v8a) WZ_T=aarch64-linux-android ;; armeabi-v7a) WZ_T=armv7-linux-androideabi ;; x86_64) WZ_T=x86_64-linux-android ;; esac
  WZ=$("$ROOT/tools/ci/libwarpzone.sh" $WZ_T)
  cmake -S "$ROOT/tools/android" -B "$B/$ABI" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=$ABI \
    -DANDROID_PLATFORM=android-21 -DSDL_SRC="$SDL" -DGTN_VERSION="$VERSION" -DGTN_WARPZONE_DIR="$WZ" -DGTN_FAULT_REPORTS=$FAULTS \
    -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-z,max-page-size=16384 -Wl,--gc-sections" >/dev/null
  cmake --build "$B/$ABI" >/dev/null
  mkdir -p "$B/apk/lib/$ABI"
  for so in libSDL2.so libmain.so; do
    f=$(find "$B/$ABI" -name "$so" -not -path "*/CMakeFiles/*" | head -1)
    "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" -o "$B/apk/lib/$ABI/$so" "$f"
  done
  echo "native $ABI: $(du -ch "$B/apk/lib/$ABI"/*.so | tail -1 | cut -f1)${WZ:+ (with Warpzone)}"
done

# Java: SDL's glue and the activity
javac -nowarn -Xlint:none -source 8 -target 8 -encoding UTF-8 -classpath "$JAR" -d "$B/classes" \
  $(find "$SDL/android-project/app/src/main/java" "$ROOT/tools/android/java" "$B/gen" -name '*.java') 2>&1 \
  | grep -v "^warning: \[options\]\|^Note: \|^[0-9]* warning" || true
"$BT/d8" --release --min-api 21 --lib "$JAR" --output "$B/apk" $(find "$B/classes" -name '*.class')

# resources, manifest, assets
cp -r "$ROOT/tools/android/res/." "$B/res/"
sed -e "s/@VERSION@/$VERSION/" -e "s/@CODE@/$CODE/" "$ROOT/tools/android/AndroidManifest.xml" > "$B/AndroidManifest.xml"
mkdir -p "$B/assets"; cp "$ROOT/CHANGELOG.md" "$ROOT/COPYING" "$ROOT/THIRD_PARTY.md" "$B/assets/"
cat "$ROOT"/third_party/fusion-pixel/OFL.txt "$ROOT"/third_party/fusion-pixel/LICENSES/*/* > "$B/assets/fusion-pixel-font-license.txt"
cp "$SDL/LICENSE.txt" "$B/assets/SDL2-license.txt"
rm -f "$B/res.zip"
"$BT/aapt2" compile --dir "$B/res" -o "$B/res.zip"
"$BT/aapt2" link -o "$B/base.apk" --manifest "$B/AndroidManifest.xml" -I "$JAR" -A "$B/assets" \
  --min-sdk-version 21 --target-sdk-version 35 --version-code "$CODE" --version-name "$VERSION" "$B/res.zip"
python3 -I - "$B/base.apk" "$B/apk" <<'PY'
import os, sys, zipfile
apk, top = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(apk, "a") as z:
    for d, _, files in os.walk(top):
        for f in sorted(files):
            p = os.path.join(d, f); name = os.path.relpath(p, top)
            # compressed (Android unpacks native libraries at install, extractNativeLibs default):
            # libwarpzone makes them large, and the download is what players wait for
            z.write(p, name, zipfile.ZIP_DEFLATED)
PY
"$BT/zipalign" -f -P 16 4 "$B/base.apk" "$B/aligned.apk"

# signing key: the release key, or a throwaway one for a test build
if [ -n "${ANDROID_KEYSTORE:-}" ]; then
  KS=$ANDROID_KEYSTORE
  : "${ANDROID_KEYSTORE_PASSWORD:?the release key needs ANDROID_KEYSTORE_PASSWORD}"
else
  KS=$B/test.jks
  export ANDROID_KEYSTORE_PASSWORD=test-key-only
  [ -f "$KS" ] || keytool -genkeypair -keystore "$KS" -storepass "$ANDROID_KEYSTORE_PASSWORD" -alias gtetrinetng \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=gtetrinet-ng test" >/dev/null 2>&1
  echo "warning: no ANDROID_KEYSTORE, signed with a test key (cannot update a released install)" >&2
fi
mkdir -p "$(dirname "$OUT")"
"$BT/apksigner" sign --ks "$KS" --ks-pass env:ANDROID_KEYSTORE_PASSWORD --ks-key-alias gtetrinetng --out "$OUT" "$B/aligned.apk"
"$BT/apksigner" verify "$OUT"
echo "apk: $OUT (version $VERSION, code $CODE, $(du -h "$OUT" | cut -f1))"
