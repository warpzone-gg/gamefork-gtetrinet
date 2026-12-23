# Playing GTetrinet NG

The full guide: controls, options, specials, online play and the LAN server. The
[README](../README.md) has the short version.

## Play over Warpzone

Title screen → Play over Warpzone (Linux, Steam Deck, Windows, Android). *Open a room here* starts
a game on this machine as usual and lists it as a public Warpzone room; the lobby shows its
code. Others pick the room from the list or *Join with a code...*; every player who joined on
their screen plays, each as their own seat (up to twelve in total). The Warpzone launcher's
Host/Join buttons start the game the same way (`--warpzone-host`, `--warpzone-join ROOM`).
How: the TetriNET protocol is unchanged. The host's embedded server is reached by guests over
Warpzone's encrypted peer channel (direct, or relayed when no direct path exists), so nobody
forwards ports; on first use the game takes a Warpzone username from player 1's name.

Achievements: twelve of our own (src/app/achieve.c, listed in packaging/warpzone/gtetrinet-ng.toml), earned
per seat on that seat's Warpzone account, offline too (Warpzone's journal sends them later).
Y on the title screen shows a seat's achievements; a new one pops up at the top of the screen.
Computer players, guests and `--demo`/`--art` runs earn none.

## Play

Press Enter (keyboard) or A (controller) to join. Select Local game; other devices can
join before the match starts. A/Start starts it. Each seat gets an independent nickname
and board. Controllers: d-pad/stick moves, Down soft-drops, Up hard-drops, A rotates clockwise / B counterclockwise,
X uses a special on the selected target, Y uses it on yourself, shoulders select targets,
Back discards a special, Start pauses, Back+Start ends the game. A disconnected seat can
be reclaimed by pressing A on an unclaimed controller. Eight fields are a dense layout.
Under TetriNET 2 rules the right trigger (or a right stick click) holds a piece.
These face, shoulder, Up, Back and right-trigger buttons can be rearranged under Options → Controller buttons.

Original look: Options → Block style → Original GTetrinet draws the blocks and field
backdrop of GTetrinet's own default theme; Original GTetrinet (small) its small theme.

Theme folders on disk: put a GTetrinet theme folder (`theme.cfg` and its blocks picture) into
the `themes` folder next to the game's settings (Linux `~/.local/share/gtetrinet-ng/gtetrinet-ng/themes/`,
Windows `%APPDATA%\gtetrinet-ng\gtetrinet-ng\themes\`; the game makes it on first start).
On Linux the themes of an old GTetrinet in `~/.gtetrinet/themes/` are offered too. They appear
under Options → Block style after the small theme, before the launcher's mods.

Block themes: GTetrinet theme folders installed as Warpzone mods (category Block themes)
appear under Options → Block style after Modern and Original GTetrinet. Install them in the
Warpzone launcher (Mods tab) or in the game: A on Options → Block style opens the theme
catalog, where A installs a theme (and picks it) or removes an installed one. Both use the
same mods folder, so either sees what the other installed; on Android the game's catalog is
the way to get them. A theme mod is a zip with the theme folder at its top (`theme.cfg`, the blocks
picture and optional sounds) or one theme per subfolder. The picture uses GTetrinet's layout
at the theme's `BlockSize` (4–64): the five colours and nine specials in the first row, the
same at half size below, then the 12×22 field backdrop and the half-size one beside it.
The sounds `Solidify`, `LineClear`, `Tetris`, `YouWin` and `YouLose` (WAV) replace the game's
own; `Drop`, `Rotate`, `SpecialLine`, `Message`, `GameStart` and `MidiFile` have no
matching effect here and are not played. Themes are per machine and look only: other players
see their own choice. The Android app does not read launcher mods yet.

TetriNET 2 rules: Options → Rules for games here → TetriNET 2 makes games hosted on this
machine use the hold piece and the five TetriNET 2 specials — Immunity (15 s, nothing from
others reaches you), Clear Column, Mutate Pieces (three odd five- or six-cell pieces),
Darkness (10 s, only the piece and its surroundings visible) and Confusion (10 s, moves and
rotations reshuffled). This is our own extension between gtetrinet-ng players: it is not
compatible with the TetriNET 2 client or its servers, and online games on classic servers
stay classic. `gtetrinet-ng-server --tn2` does the same for a LAN server. What TetriNET 2
had and what is still missing: [TN2-PARITY.md](TN2-PARITY.md).

Host settings: press A on Options → Rules for games here to choose, for games hosted on this
machine, specials on or off ("pure"), how many cleared lines bring a special (1–4), rows of
garbage everyone starts with (none to 10), the piece mix (classic, no S/Z pieces, more
long bars, or your own: A on "Own piece mix" gives each of the seven pieces a share from 0 to
10 and shows the percentages that makes) and the pause before the next piece (each player's
own, none, 150, 300, 500 or 1000 ms). The lobby shows anything that differs from the classic
defaults. All but the pause are ordinary TetriNET 1.13 game settings, so classic clients get
them too; the pause is an addition of ours that other clients ignore (they keep their own).
The LAN server takes `--pure`, `--special-lines N`, `--garbage N`, `--pieces
classic|nosz|bars` or seven shares (`--pieces 3,1,1,1,0,0,1` for I,O,J,L,Z,S,T) and
`--entry-delay MS`.

Keyboard: arrows move/rotate, Space drops, X rotates clockwise / Z counterclockwise, S uses a special, Q/E or Tab
changes target, 1–8 uses it on a numbered player, D discards, C or Shift holds and V shuffles your specials (TetriNET 2 rules), P pauses. `--nick Name`
sets your nickname.

Playing online: "Play online" lists the servers you played on (up to six, newest first)
and the public servers tetrinet.de, tetrinet.fr and tetrinet.us. Each is asked in the
background, with the TetriNET query protocol that tetrinetx and its descendants speak, how
many are playing and which channels it has; servers without that protocol show as
"online" with their response time. A/Enter connects, X/S asks again, Y/N switches
classic/TetriFast, B goes back. "Type an address..." opens an address entry with a
controller keyboard (`host`, `host:port`, or an IPv6 address as `[addr]:port`). Everybody who joined plays on that server,
each as their own player, in the server's first channel. Our own server answers the
same queries; `gtetrinet-ng-server --query HOST[:PORT]` shows what a server says.

Names: after joining, press Y on your controller (N on the keyboard) on the title screen
to type your name with the on-screen keyboard (Y switches capitals, X deletes, Start
saves, B cancels); a keyboard can type directly. A name is one word of up to 15
characters and is saved for that seat (P1–P8), so it comes back the next time someone
joins there. Seats without their own name use P1's name with a number.

Computer opponents: in the lobby of a game on this machine ("Play here"), X (keyboard S)
adds a computer player, LB (Q) removes the last one and RB (E/Tab) cycles their strength
— Easy (slow, misplaces a piece now and then), Normal or Hard — which is saved. They take
free seats up to twelve, move and clear lines, use specials and keep their seats between
games until the session ends. They are never added to someone else's online server.

On the title screen, controller X or keyboard S opens Options, even before joining.
Up/Down picks a row; Left/Right or A changes it, Y restores its default and
B/Esc/Start returns. All choices are saved; a failed save shows a warning and keeps
the choice for the current run.

- **Movement repeat** cycles Normal (170 ms delay, 50 ms interval), Relaxed
  (250/100 ms) and Fast (120/30 ms) for held Left/Right on every local
  keyboard/controller. Missing or invalid preferences keep Normal. Soft drop and
  rotation keep their own behavior.
- **Language / Sprache / Langue / Idioma / 语言 / Язык**: Automatic (the Warpzone launcher's
  language, else the system's preferred one), English, Deutsch, Français, Español, 简体中文
  or Русский. Every language covers menus, hints, Warpzone screens, special names and
  effect labels, status/error messages and the game's own lobby/attack messages; the
  Windows fault dialog and the Linux launcher's messages follow the same choice.
  Traditional Chinese systems get English. Changelog entries, chat, server messages, team
  names and operating-system error texts stay as written. Chinese uses GNU Unifont's 16x16
  glyphs (8x8 Fusion Pixel glyphs for the small text of many-player games) and only has the
  characters the game's own texts use, so other Chinese text (nicknames, chat) shows `?`.
  `--lang auto|en|de|fr|es|zh-Hans|ru` overrides it for one run without saving.
- **Controller buttons** opens a list of the eight in-game actions (rotate clockwise and
  counterclockwise, hard drop, special on target / on yourself, previous / next target,
  discard). Pick one, press A, then press the controller button it should use; the action
  that had that button takes the old one, so nothing is ever unbound. Y restores the
  standard layout. Up, A, B, X, Y, LB, RB and Back can be assigned (the left stick's up
  and the triggers follow Up and LB/RB). Left/Right/Down, Start, Back+Start and all menus
  stay fixed. The layout is shared by every controller and is used only in a game; the
  keyboard keeps its classic keys.
- **Sound effects**: Off, Quiet, Normal or Loud. The game plays short synthesized sounds
  (no audio files) when a piece lands, for one to four cleared lines, when a special is
  used, when one hits (harmful, helpful and mixed effects sound different), on topping
  out and on winning. The screen is shared, so the same sound plays once even when
  several players trigger it at the same moment. Changing the level plays a sample.
- **Controller rumble**: On or Off. The controller of the player concerned rumbles when
  a harmful special hits them (a light tap for a helpful one), when they clear four lines,
  top out or win — on a shared screen it is how you know it was you. The keyboard has none.

Special tiles keep their classic letters and show their effect on the **recipient**:
green `+HELP` (C clear line, N nuke field, G gravity), red `-HURT` (A add line),
amber `?MIX` (R random clear, S switch fields, B clear specials, Q quake, O bomb).
The next queued special has a symbol and category word below the inventory, so color
is not the only cue. Very small field/queue tiles cannot fit a letter; the next-special
label still identifies it. Under TARGET, `+You`/`-You` or `+Them`/`-Them` describes
the selected recipient; `?MIX` means inspect their field, and `?Both` means a swap
changes both players' fields (`?Self` when aimed at yourself).

Helping yourself or a teammate usually helps your side; helping an opponent helps
them. Adding a line hurts the chosen recipient, even yourself. Random clears can
open holes; clearing specials prevents collecting them but can also remove bombs;
quakes shift rows, and bombs scatter nearby cells. Swaps trade the sender's and
target's fields with the classic six-row safety rule. These categories are guidance,
not a guarantee of a win or loss. X/S sends to the selected target (automatically
selecting a live player if necessary); Y always uses the next special on yourself.
Aim with the shoulders/Q/E before sending. Colors never change targeting or the
classic wire protocol.

LAN server: `bin/gtetrinet-ng-server --port 31457 --slots 6` (Windows: server EXE).
Our local game hosts on 31457, or a free port if busy; both listen on IPv6 and IPv4. Firewall/router configuration is
your responsibility. Only use more than six slots (up to 12) with clients that support our extension.
Limits for a server on the internet: at most 32 connections waiting to log in (12 from one
address or IPv6 /64), 15 seconds to log in, 32 query commands per connection; a player's
messages are read at 100 per second (200 in a burst) and one with 16 KiB waiting is dropped
as a flood, as is one that stops reading (1 MiB unsent). Every build runs a fuzz test
(tests/test_fuzz.c) that throws mangled messages at every parser and attacks a live server
while two players keep playing. That is hardening, not a security audit.
