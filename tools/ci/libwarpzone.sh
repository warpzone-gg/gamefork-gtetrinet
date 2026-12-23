#!/usr/bin/env bash
# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# Fetches one libwarpzone package from the Warpzone platform's GitHub releases, at the version
# pinned in packaging/warpzone/libwarpzone-version, checks it against the release's SHA256SUMS
# and unpacks it once into $GTN_DEPS/libwarpzone (default .tools/). Prints the package folder.
#
#   tools/ci/libwarpzone.sh x86_64-linux-gnu|x86_64-windows-gnu|universal-apple-darwin|
#                           aarch64-linux-android|armv7-linux-androideabi|x86_64-linux-android
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=${1:?target}
V=$(tr -d ' \n' < "$ROOT/packaging/warpzone/libwarpzone-version")
D=${GTN_DEPS:-$ROOT/.tools}/libwarpzone
P=libwarpzone-$V-$T
[ -f "$D/$P/lib/libwarpzone.a" ] && { echo "$D/$P"; exit 0; }
case $T in *windows*) A=$P.zip ;; *) A=$P.tar.gz ;; esac
URL=https://github.com/warpzone-gg/warpzone/releases/download/v$V
mkdir -p "$D/dl"
[ -s "$D/dl/SHA256SUMS-$V" ] || curl -fsSL --retry 3 -o "$D/dl/SHA256SUMS-$V" "$URL/SHA256SUMS"
[ -s "$D/dl/$A" ] || curl -fsSL --retry 3 -o "$D/dl/$A" "$URL/$A"
(cd "$D/dl" && grep " $A\$" "SHA256SUMS-$V" | (command -v sha256sum >/dev/null && sha256sum -c --quiet || shasum -a 256 -c --quiet)) >&2
rm -rf "${D:?}/$P"
case $A in *.zip) python3 -I -m zipfile -e "$D/dl/$A" "$D" ;; *) tar -C "$D" -xzf "$D/dl/$A" ;; esac
[ -f "$D/$P/lib/libwarpzone.a" ] || { echo "libwarpzone: $A has no lib/libwarpzone.a" >&2; exit 1; }
echo "$D/$P"
