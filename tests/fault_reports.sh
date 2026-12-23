#!/bin/sh
# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# Fault reports to Warpzone (src/app/fault.c) with the stand-in libwarpzone: a crash leaves a
# note, the next start sends it (signal, frames without folder names) and deletes it; a refused
# report stays pending for the start after; a fault sends its fixed name only; GTN_NO_REPORT=1
# sends nothing and leaves no note.
set -e
GAME=$1
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=$D/home XDG_DATA_HOME=$D/home/data
unset GTN_NO_REPORT GTN_FAKE_WZ_FAIL
R=$D/reports.txt
export GTN_FAKE_WZ_REPORTS=$R
PREF=$XDG_DATA_HOME/gtetrinet-ng/gtetrinet-ng
# macOS: SDL_GetPrefPath is in the account's real home whatever $HOME says
if [ "$(uname)" = Darwin ]; then
    PREF="$(python3 -c 'import os, pwd; print(pwd.getpwuid(os.getuid()).pw_dir)')/Library/Application Support/gtetrinet-ng/gtetrinet-ng"
    rm -f "$PREF/crash-note.txt" "$PREF/crash-pending.txt"
fi
fail() { echo "FAIL: $*"; [ -f "$R" ] && cat "$R"; exit 1; }
lines() { [ -f "$R" ] && wc -l < "$R" | tr -d ' ' || echo 0; }

# 1. crash -> note with the signal; GTN_TEST_CRASH exits 77 under ASan (no crash handler)
rc=0; GTN_TEST_CRASH=1 "$GAME" --version > "$D/crash.log" 2>&1 || rc=$?
[ "$rc" = 77 ] && { echo "skipped: no crash handler in this build (ASan)"; exit 77; }
[ "$rc" -gt 128 ] || fail "crash run exited $rc"
grep -q "^signal 11" "$PREF/crash-note.txt" || fail "no crash note"
[ "$(lines)" = 0 ] || fail "crash reported before the next start"

# 2. next start refused -> stays pending
GTN_FAKE_WZ_FAIL=1 "$GAME" --version > /dev/null 2>&1
[ -s "$PREF/crash-pending.txt" ] || fail "refused report not kept"
[ ! -s "$PREF/crash-note.txt" ] || fail "note not cleared after the start"

# 3. next start sends it, deletes the pending note
"$GAME" --version > /dev/null 2>&1
[ "$(lines)" = 1 ] || fail "crash not reported once"
grep -q "game=gtetrinet-ng version=.* kind=crash title=crash (signal 11) detail=gtetrinet-ng .*previous start|signal 11|" "$R" || fail "crash report shape"
# frames as glibc ("gtetrinet-ng(+0x...)") or macOS ("1   gtetrinet-ng   0x... on_crash + 100") prints them
grep -q "|gtetrinet-ng[-a-z]*(+0x" "$R" || grep -q "|[0-9]* *gtetrinet-ng[-a-z]* *0x" "$R" || fail "no frames in the crash report"
grep "kind=crash" "$R" | grep -q "$D" && fail "folder names in the crash report"
[ ! -e "$PREF/crash-pending.txt" ] || fail "pending note not deleted"
"$GAME" --version > /dev/null 2>&1
[ "$(lines)" = 1 ] || fail "crash reported twice"

# 4. a fault sends its name, not its detail
rc=0; GTN_TEST_FAULT=1 "$GAME" > /dev/null 2>&1 || rc=$?
[ "$rc" = 1 ] || fail "fault run exited $rc"
grep -q "kind=bug title=test fault detail=gtetrinet-ng .*: application fault: test fault$" "$R" || fail "fault report shape"
grep -q "Users" "$R" && fail "fault detail left the device"

# 5. GTN_NO_REPORT=1: no note, nothing sent
rm -f "$PREF/crash-note.txt"
GTN_NO_REPORT=1 GTN_TEST_CRASH=1 "$GAME" --version > /dev/null 2>&1 || true
[ ! -s "$PREF/crash-note.txt" ] || fail "note written with GTN_NO_REPORT=1"
GTN_NO_REPORT=1 GTN_TEST_FAULT=1 "$GAME" > /dev/null 2>&1 || true
[ "$(lines)" = 2 ] || fail "reported with GTN_NO_REPORT=1"
echo "fault reports: crash sent on the next start (kept while refused), fault name sent, opt-out honoured"
