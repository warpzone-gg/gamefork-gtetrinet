#!/bin/sh
# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# A Warpzone key without a name (stand-in libwarpzone, GTN_FAKE_WZ_NOACCOUNT=1): a plain start
# must not claim the nickname as a Warpzone username (a warp-UI report of 2026-11-08 saw 0.1.28
# register "Player" at start); going online (here: a launcher host) registers it once.
set -e
GAME=$1
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy} SDL_AUDIODRIVER=dummy GTN_NO_REPORT=1 GTN_FAKE_WZ_NOACCOUNT=1
export GTN_FAKE_WZ_PORT=$((40000 + $$ % 20000))
mkdir -p "$D/a" "$D/b"
HOME=$D/a XDG_DATA_HOME=$D/a "$GAME" --window --demo 1 --nick Player --frames 300 > "$D/plain.log" 2>&1 || true
if grep -q "fake: register" "$D/plain.log"; then cat "$D/plain.log"; echo "FAIL: registered a name at start"; exit 1; fi
HOME=$D/b XDG_DATA_HOME=$D/b "$GAME" --window --warpzone-host --demo 1 --nick Nora --frames 300 > "$D/host.log" 2>&1 || true
grep -q "fake: register Nora" "$D/host.log" || { cat "$D/host.log"; echo "FAIL: no registration when hosting"; exit 1; }
[ "$(grep -c "fake: register" "$D/host.log")" = 1 ] || { echo "FAIL: registered more than once"; exit 1; }
echo "warpzone register: nothing at start, once when going online"
