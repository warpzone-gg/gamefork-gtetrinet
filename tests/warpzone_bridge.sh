#!/bin/sh
# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# Play over Warpzone, end to end through the bridge (src/app/warpzone.c) with a stand-in
# libwarpzone (tests/fake_warpzone.c): a host with one player opens a room, a guest with two
# players joins it, the host starts once all three are in the lobby, and every process must
# end in the running game with three players. The TetriNET bytes go game client -> guest
# bridge -> "Warpzone" -> host bridge -> embedded server and back.
set -e
GAME=$1
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy} SDL_AUDIODRIVER=dummy GTN_NO_REPORT=1
export GTN_FAKE_WZ_PORT=$((40000 + $$ % 20000))
mkdir -p "$D/h" "$D/g"
HOME=$D/h XDG_DATA_HOME=$D/h GTN_DEMO_WAIT=3 "$GAME" --window --warpzone-host --demo 1 --nick host --frames 3600 > "$D/host.log" 2>&1 &
HP=$!
sleep 1
HOME=$D/g XDG_DATA_HOME=$D/g "$GAME" --window --warpzone-join fakeroom --demo 2 --demo-lobby --nick guest --frames 2200 > "$D/guest.log" 2>&1 || true
wait $HP || true
cat "$D/host.log" "$D/guest.log" | grep -v "^INFO: Disconnected" || true
grep -q "demo: game started with 3 players" "$D/host.log"
grep -q "demo end: in game, 3 players present" "$D/guest.log"
echo "warpzone bridge: host and guest played one game with 3 players"
