#!/usr/bin/env bash
# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# Fetches the Android toolchain once into .toolchain/android (kept between runs; never in $HOME):
# Temurin JDK 17, Android build-tools 35.0.1 and platform 35 (aapt2, d8, zipalign, apksigner,
# android.jar), NDK r27d and the SDL2 2.30.12 source (its Java glue and android build).
# Digests are pinned in tools/android/SHA256SUMS (trust on first use: recorded at the first
# download, then every later download must match).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=$ROOT/.toolchain/android
SUMS=$ROOT/tools/android/SHA256SUMS
mkdir -p "$T/dl"
touch "$SUMS"
fetch() { # name url
  local f=$T/dl/$1
  if [ ! -s "$f" ]; then curl -fsSL --retry 3 -o "$f.part" "$2"; mv "$f.part" "$f"; fi
  local got; got=$(sha256sum "$f" | cut -d' ' -f1)
  if grep -q " $1\$" "$SUMS"; then
    grep -q "^$got  $1\$" "$SUMS" || { echo "sha256 mismatch for $1" >&2; exit 1; }
  else echo "$got  $1" >> "$SUMS"; fi
}
unz() { # name dest
  [ -e "$2/.done" ] && return 0
  rm -rf "$2.tmp"; mkdir -p "$2.tmp"
  case $1 in *.zip) python3 -I "$ROOT/tools/android/unzip.py" "$T/dl/$1" "$2.tmp" ;; *) tar -C "$2.tmp" -xf "$T/dl/$1" ;; esac
  rm -rf "$2"; mv "$2.tmp" "$2"; touch "$2/.done"
}
fetch jdk17.tar.gz "https://github.com/adoptium/temurin17-binaries/releases/download/jdk-17.0.13%2B11/OpenJDK17U-jdk_x64_linux_hotspot_17.0.13_11.tar.gz"
fetch build-tools_r35.0.1_linux.zip https://dl.google.com/android/repository/build-tools_r35.0.1_linux.zip
fetch platform-35_r02.zip https://dl.google.com/android/repository/platform-35_r02.zip
fetch android-ndk-r27d-linux.zip https://dl.google.com/android/repository/android-ndk-r27d-linux.zip
fetch SDL2-2.30.12.tar.gz https://github.com/libsdl-org/SDL/releases/download/release-2.30.12/SDL2-2.30.12.tar.gz
unz jdk17.tar.gz "$T/jdk"
unz build-tools_r35.0.1_linux.zip "$T/build-tools"
unz platform-35_r02.zip "$T/platform"
unz android-ndk-r27d-linux.zip "$T/ndk"
unz SDL2-2.30.12.tar.gz "$T/sdl"
echo "toolchain ready in $T"
