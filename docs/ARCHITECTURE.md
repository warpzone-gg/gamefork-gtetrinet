# Architecture

The archived GTK2 client is retained unchanged under legacy/. Its GNOME2, GConf and
ESD dependencies are unsuitable for a Windows/Deck distribution, so the active frontend
is C11 + SDL2 rather than another GTK port. This avoids two rendering/input stacks.

src/core owns rules, deterministic RNG, the TetriNET 1.13 login and framed TCP messages,
client sessions and the server. It does not depend on SDL. src/app owns SDL rendering,
controller identity, per-player input repeat, preferences and screens. The font is the
public-domain font8x8 bitmap; no proprietary artwork is bundled.

Each local player has a separate client, socket, nickname, field and special inventory.
The embedded server uses exactly those TCP connections, so offline and LAN matches share
the same rules/message path. The standalone server defaults to six slots (`--slots` up to 12); the local game
uses twelve. Slots 7-12 are an extension between our own clients (slot numbers stay decimal
words, so no message changes). Standard clients normally display only six: use six slots when
mixing clients. The extension does not make a match of more than six interoperable with
classic clients.

Controllers are identified by SDL instance id, not discovery index. A disconnect retains
the seat, and a new unclaimed controller can take it over with A. The `input_virtual`
CTest attaches SDL virtual gamecontrollers and drives their buttons/axes through SDL's
event queue, including actual attach/detach events. Eight independent TCP players,
concurrent held inputs, middle-seat leave/rejoin, capacity rejection and replacement
with preserved session identity are covered. This requires SDL 2.0.14 or newer.
Physical Deck/Steam Input, suspend/resume and dock/undock checks remain open;
virtual devices and demonstration bots cannot certify them.
SDL2 gamepad API reference: https://wiki.libsdl.org/SDL2/CategoryGameController

Packaging keeps a native binary and optional bundled SDL2 beside a launcher. Linux
installation uses versioned folders and atomic current-symlink replacement, validating
SHA256SUMS before extracting. Failed/offline updates keep the last installed game.
Releases are built by the release workflow (tools/ci/build-release.sh) and hosted on
warpzone.gg, which installs and updates them; the archives are flat and the descriptor
(packaging/warpzone/gtetrinet-ng.toml) starts bin/gtetrinet-ng, gtetrinet-ng.exe or the macOS
app. Release builds (GTN_FAULT_REPORTS=ON, with libwarpzone) report faults only to Warpzone's
feedback API: a fault sends its fixed name with the version and platform
(wz_report_problem in a background thread, src/app/fault.c), never raw application logs,
nicknames, server addresses or filesystem paths; Android sends uncaught Java exceptions the
same way (GameActivity.nativeReport). A crash writes
crash-note.txt in the settings folder from the signal handler (signal + frames), the next
start turns it into crash-pending.txt with folders cut off and sends it (kind "crash"),
deleting it once the server took it.

Replays (src/core/tn_replay.c, src/app/replay.c): every game is recorded through the
Warpzone kit's replay writer. The "simulation" the kit snapshots and steps is a viewer state of
all fields, levels, teams and specials; its inputs are records made from the first local
client's message stream (tn_client.tap, in and out), per seat, holding no names or text a
player wrote. The wire protocol is unchanged; the viewer replays the records.

Interoperability: tests/interop.sh builds tetrinetx 1.13.16 from its pinned source release,
starts Debian/Ubuntu's tetrinet-server and our own server, and runs test_interop (two core
clients: login, chat, teams, specials, a won game twice, a taken nickname, a full server)
and test_online (the game joining with four seats through its online entry) against each.
Both third-party servers only decode the classic "tetrisstart" login and hang up on
TetriFast; tetrinetx seats a seventh player in its next channel instead of refusing; and
tetrinet-server dies of SIGPIPE when it relays a leave to a client that hung up in the same
instant, so the game leaves someone else's server one seat at a time.

This is a preview. Public-host security hardening and
actual Deck/eight-device verification are open acceptance tasks, not proven by self-tests.
