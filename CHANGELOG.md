# Changelog

## 0.1.41 — 2026-12-23

Block themes from inside the game: press A on Options → Block style to open the theme
catalog of warpzone.gg. A installs a theme and switches to it, A on an installed one removes
it again. This works the same on every system, so the Android app now gets block themes
too; on the computer the launcher's Mods tab and the game's catalog share the same themes.

## 0.1.40 — 2026-12-23

GTetrinet NG is now open source on GitHub (github.com/warpzone-gg/gamefork-gtetrinet), and
every release is built there for Linux, Windows, Android and, new, macOS (one app for Apple
Silicon and Intel Macs). Online games go through warpzone.gg. When the game crashes it now
tells Warpzone about it on the next start, on every system, without any personal data;
the Linux and Windows start scripts no longer send anything themselves.

## 0.1.39 — 2026-12-01

More block styles. Options → Block style now also offers Original GTetrinet (small), the
small theme GTetrinet shipped. You can also use GTetrinet theme folders without the launcher:
put the folder into `themes` next to the game's settings (the game makes that folder for
you), and on Linux the themes of an old GTetrinet in `~/.gtetrinet/themes` show up as well.
An achievement earned in the last moments of a game is sent before the game closes.

## 0.1.38 — 2026-11-29

More host settings for games on your machine (Options → Rules for games here). Pieces has a
fourth choice, Own piece mix: press A on it and give each of the seven pieces a share from 0
to 10; the page shows how often each will come. A new row sets the pause before the next
piece for everybody in the game: each player's own (as before), none, or 150 to 1000 ms.
Under the TetriNET 2 rule set you can shuffle your specials: it costs the first one and puts
the others in a new order (left stick click on a controller, V on the keyboard, SHUFFLE on a
touch screen; the button can be changed under Controller buttons).

## 0.1.37 — 2026-11-24

Six computer strengths with ratings. Next to Easy, Normal and Hard the lobby now offers
Beginner, Skilled and Expert. RB (E on the keyboard) steps through them from the weakest to
the strongest, and each shows its rating next to its name, for example "Hard (2740)". The
ratings come from thousands of games the computer players played against each other, and
Expert plays with a style it learned that way: it keeps a column open for four-line clears.
Computer players also keep placing pieces while they hold a special they are saving, instead
of standing still.

## 0.1.36 — 2026-11-21

Block themes (Linux and Windows). Themes made for GTetrinet can now be added as mods in the Warpzone launcher
(Mods tab, Block themes) and picked under Options → Block style, after Modern and Original
GTetrinet: their blocks, specials and field backgrounds, and their sounds for a piece
landing, line clears, tetrises, winning and losing. The game finds newly added themes when
you open Options. Your choice is kept even while a theme is removed, and comes back with it.

## 0.1.35 — 2026-11-20

Ranked games, leaderboards and watching. Play over Warpzone has two new entries. Ranked
games...: pick 1 vs 1 or a free-for-all of four or six players and wait in the queue; when a
match is found everybody joins it by themselves, the game starts once all are there and
everyone plays with the standard rules, one player per machine under their Warpzone name.
The order players went out in decides the result, and your rating (it starts at 1500) and
place show on the same screen for the current season, with the top ten. Leaderboards...:
the most wins, lines, tetrises (four lines at once) and specials used, and the best single
game in points, for every player with a Warpzone account; your own line shows even when you
are not in the top ten. And rooms can now be watched: Y on a room in the list (or Watch in
the Warpzone launcher) shows every field live, a moment behind, without taking a seat and
without anyone seeing you. Ranked games can be watched too, two minutes behind.

## 0.1.34 — 2026-11-20 (preview)

Ranked games, leaderboards and watching. Play over Warpzone has two new entries. Ranked
games...: pick 1 vs 1 or a free-for-all of four or six players and wait in the queue; when a
match is found everybody joins it by themselves, the game starts once all are there and
everyone plays with the standard rules, one player per machine under their Warpzone name.
The order players went out in decides the result, and your rating (it starts at 1500) and
place show on the same screen for the current season, with the top ten. Leaderboards...:
the most wins, lines, tetrises (four lines at once) and specials used, and the best single
game in points, for every player with a Warpzone account; your own line shows even when you
are not in the top ten. And rooms can now be watched: Y on a room in the list (or Watch in
the Warpzone launcher) shows every field live, a moment behind, without taking a seat and
without anyone seeing you. Ranked games can be watched too, two minutes behind.

## 0.1.33 — 2026-11-19

Replays. Every game you play is now recorded by itself, offline and online alike, and the
title screen has a new entry, Replays, listing the last 50 with their date, length and
players. Watch one with every player's field side by side, their levels and teams, the
latest special and who won; A pauses and plays, Left/Right jump 10 seconds, Up/Down change
the speed (from half to eight times), LB starts over and B goes back. Marks on the time bar
show when someone lost (grey) and who won (gold). The Warpzone launcher can open a replay
straight in the game as well. Replays keep names only in their header, never chat.

## 0.1.32 — 2026-11-17

Achievements. Twelve of our own to earn, each player on their own Warpzone account, also
offline and with several players on one screen: play a game to the end, win one, clear four
lines with one piece, use a special, let Immunity stop an attack, clear 50 lines in a game,
win after five specials hit you, win a game of six or more, beat a Hard computer player, win
as a team, win ten games, and play with four or more people on one screen. A new one pops up
at the top of the screen with the player's name. Y (or N) on the title screen → Achievements
shows what you have so far, with a picture for each; Left/Right reads what each one asks.
Computer players, guests without an account and demo games earn none. The Warpzone launcher
lists them with all your other achievements once the game has sent them.

## 0.1.31 — 2026-11-16

Friends on Warpzone. Play over Warpzone → Friends... shows your friends (who is online and
what they play), requests waiting for your answer, the ones you sent, and your own friend
code. Add a friend by their Warpzone name or by their friend code; accept or decline with
A or X; remove or block a friend with X or Y, pressed twice so nothing goes by accident (a
blocked player is not told). Open a room for friends only: it has no code and only your
friends see it, at the top of their room list. A on a friend whose room is open joins it,
with everybody on your screen. A friend request shows up as soon as it arrives. Friends see
you as playing TetriNET while the game runs.

## 0.1.30 — 2026-11-10

The game now speaks six languages: English, Deutsch, Français, Español, 简体中文 and Русский.
Options → Language lists them all (each under its own name); Automatic follows the Warpzone
launcher's language, else the system's. Menus, hints, the Warpzone screens, special names, the
game's lobby and attack messages and the Windows/Linux launcher's fault messages are
translated; the changelog stays English. Cyrillic letters have their own 8x8 pixel font,
Chinese uses GNU Unifont glyphs, with a small 8x8 Chinese pixel font (Fusion Pixel) for the
small text of games with many fields. Traditional Chinese systems get English for now.

## 0.1.29 — 2026-11-08

The warp menu (Start or Esc while playing) no longer hides the game: it is a smaller,
see-through panel over the dimmed fields with a small PAUSED line, the actions with their
buttons in one column, a ring that fills while you hold B (or Q) to quit to the menu, and a
tile for every seat: its number, the player, what plays it (controller, keyboard, touch keys,
computer, idle or online) and the team, free seats included. Change mode shows the rules over
the dimmed game instead of replacing the screen. The game no longer signs up its nickname as
your Warpzone name at start; it does so only when you go online through Warpzone. A window
that would not fit the desktop (1280x800 on the Steam Deck's desktop) is made smaller so its
title bar stays on screen.

## 0.1.28 — 2026-11-08

Android: the game's account list now shows exactly the players of the Warpzone app, with their
names, and the player picked there is the first one (Warpzone app 0.3.26 or newer; older ones
still hand over only the current player). After a player switch in the Warpzone app the first
player keeps their name instead of showing as "Player".

## 0.1.27 — 2026-11-07

Every Warpzone account keeps its own game settings: controller buttons, key repeat, sound,
rumble, block style, language, the rules for games hosted here, computer strength and the
recent servers belong to the player in the first seat (or, before anyone has joined, to the
player picked in the Warpzone app). When the first seat switches to another account, the game
keeps the old player's settings and loads the new player's; a player new to this machine
starts with the defaults. The settings of earlier versions go to the first player once.
Display mode, resolution and volume stay the machine's, as in every Warpzone game.

## 0.1.26 — 2026-11-05

Android: the game plays as the player picked in the Warpzone app. When you pick another
player there and start TetriNET again while it is still running in the background, the game
starts over as that player (or straight into the room you chose) instead of carrying on with
the old one. When the Warpzone app names the player for the first seat, that seat is them,
not the account this game used last (on every platform).

## 0.1.25 — 2026-11-05

Every player on the screen can have their own Warpzone account: Y (or N on the keyboard) on
the title screen opens your player setup, where the first choice is the account. Cycle through
the accounts on this machine, enter a link code from another machine, or make a new account
with your name. Your team is kept with the account and set again the next time, and the setup
shows your games, wins and best lines. Progress and settings sync to the account: when
Warpzone has newer progress the game asks before using it, and on quit it asks before
uploading (both with "always"). Everything works offline and goes up later.
Warp: the new first entry on the title menu (and the launcher's Warp button) starts a game
here straight away with the rules and computer players this group of players had last time.
Start or Esc in a game now opens a pause menu with the same layout as every Warpzone game:
Resume, Change mode (the rules for the next game), Switch game (everybody comes along),
Players and Quit to menu (hold B or Q). On the Players page each seat can be handed to the
computer, set idle, taken back or removed, and computer players can be added for the next
game. When a controller drops out, or a remote player leaves a game hosted here, the game
pauses and the menu says why; any controller that presses A takes over a lost, idle or
computer seat in the running game, and new players join from the next game (TetriNET lets
nobody into a game already running).
The hint bars show controller buttons as proper glyphs while a controller is in use, and
keyboard keys after the keyboard was used. The launcher's display mode, resolution, effects
volume and language apply to the game too.

## 0.1.24 — 2026-11-05

If the game crashes or hits an error on Linux or Windows, it now tells Warpzone by itself, so
the fault can be fixed: after a crash, the next start sends where it happened once (no names,
folders, servers or chat). `GTN_NO_REPORT=1` still turns every report off.
Play over Warpzone uses the current Warpzone client library.

## 0.1.23 — 2026-11-04

Android: the swipe gestures on the field are gone; in a game only the buttons play, and a
finger on the field does nothing. With TetriNET 2 rules a HOLD button sits above the turn
buttons. Held upright (portrait), the game and the menus sit at the top and every button lies
in a band below them, so nothing covers a field anymore.
Shorter pause between pieces: the next piece comes after 0.3 seconds instead of a full second
(TetriFast still has none). Left, right, turns and hold pressed during that pause are not lost:
they move the next piece as soon as it appears, and a held direction keeps moving it.
The see-through touch buttons are evenly see-through now: their corners and the overlapping
parts of the icons no longer show darker or lighter spots.
## 0.1.22 — 2026-11-03

Android feels like a phone game now. Menus are tapped directly: tap a menu entry, a server, a
Warpzone room or a key of the on-screen keyboard, and tap the left or right side of an option
to change it. The d-pad is gone from the menus; what is left are the screen's own buttons beside
the picture, Back at the top left and the main action (Start, Save, Connect) in yellow at the
bottom right. Tapping a game on the title screen joins and starts it in one go.
In a game, swipe on your field: drag sideways to move, tap to turn, drag down to drop softly,
flick down to drop, flick up to hold a piece (TetriNET 2). The keys are still there too.
Keys and taps give a short vibration like the system keyboard (Controller rumble Off turns it
off). The news scroll with a finger. While paused, END ends the game. No Quit entry on Android
(Back or Home leave, as in other apps); the start screen and bars use the game's own colours.
Tablets keep the menu buttons beside the picture instead of over the lists.
The Android icon's T piece sits in the visual centre of the icon, and the app is called
TetriNET on the phone, after the original game.

## 0.1.21 — 2026-11-03

Twelve players on one screen. A game on this machine (Play here, or a room over Warpzone) now
seats up to twelve players: controllers, the keyboard and computer players together. The title
screen shows the seats in two rows of six, the lobby lists all twelve, and with nine or more
players the game screen fits every field side by side; the target and the special hints then
sit under each field so names stay readable. Players 9 to 12 have their own colours, and their
names can be set like everyone else's.
TetriNET servers elsewhere still take six players; the LAN server takes up to twelve with
`--slots 12` (only for players using this game).

## 0.1.20 — 2026-11-03

Touch controls made for TetriNET. On a phone the keys now say what they do: in a game, left,
right and down on the left; turn left, turn right and drop on the right; choose the target for
your specials and use them (on the target or on yourself) above; Pause and Discard at the top.
In the menus the keys are named after what they do on that screen (Join, Options, Start,
+Bot, Back...), and keys that do nothing there are gone. The game now fills the whole screen,
so the status bar no longer hides the top keys, and the keys stay clear of camera cutouts and
rounded corners.
New Android icon: a white T piece on blue.
Joining a Warpzone room straight from a link now also works for a player who has no Warpzone
name yet: the name is registered first, then the game joins.

## 0.1.19 — 2026-11-02

Play over Warpzone, and Android. The title screen has a new entry, Play over Warpzone: open a
room and everybody on this screen plays in it, or join someone else's room from the list or
with its code. Players on Linux, the Steam Deck, Windows and Android meet there without
opening ports; each joined controller still plays as its own player, and the lobby shows the
room's code.
The Warpzone launcher's Host and Join buttons start the game straight into a room.

GTetrinet NG now also runs on Android phones and tablets (Android 5 or newer), installed from
the Warpzone app. Touch controls appear on the screen: a d-pad on the left, A/B/X/Y on the
right, LB, RB, Back and Start along the top; a game controller works too and hides them.
Android plays everything the other versions do: on one screen, over Warpzone with phones and
computers alike, on your own network and on TetriNET servers.

## 0.1.18 — 2026-11-02

Through Warpzone. GTetrinet NG now comes from the Warpzone launcher on Linux, the Steam Deck
and Windows, which installs and updates it by itself. When the game or its Linux/Windows
launcher fails, it sends a short anonymous fault report (version, platform and the kind of
fault; never logs, names or paths) so the fault can be fixed. The game itself is unchanged
from 0.1.17. There is no macOS build in this release.

## 0.1.17 — 2026-10-20

macOS. A new download, gtetrinet-ng-macos-universal.zip, holds GTetrinet NG.app for macOS 11
or newer on Apple Silicon and Intel Macs, with SDL2 inside. It is not notarized: on first
start open System Settings → Privacy & Security and click Open Anyway (see the README). The
Mac build is tested on GitHub's macOS machines; it has not been played on a Mac with real
controllers yet. The tests now also wait for every local player's game to start on systems
that deliver network data a moment later.

## 0.1.16 — 2026-10-17

Host settings. Press A on Options → Rules for games here to set up games hosted on this
machine: specials on or off (a "pure" game), how many cleared lines bring a special, rows
of garbage everyone starts with, and the piece mix — classic, no S and Z pieces, or more
long bars. The lobby shows what the next game will be played with. The LAN server has the
same choices as `--pure`, `--special-lines`, `--garbage` and `--pieces`.

## 0.1.15 — 2026-10-17

The installer speaks German. On a German desktop, or once the game's language is set to
Deutsch, the Linux and Steam Deck installer asks, warns and confirms in German (with Ja/Nein
buttons), and its menu entries carry German names. The Windows Play.cmd now shows a short
message when the game ends with a fault or cannot start, in German or English.

## 0.1.14 — 2026-10-16

The original GTetrinet look. Options → Block style → Original GTetrinet draws the blocks,
the lettered specials and the shaded field backdrop from GTetrinet's own default theme
(the blocks.png that shipped with it, now built into the game), in every field and at
every size; small fields use the theme's small blocks. Specials keep a thin frame in their
effect color, so help and harm still read apart. The TetriNET 2 specials, which the old
theme never had, keep the modern look. Modern stays the default.

## 0.1.13 — 2026-10-16

Server limits for hosting on the internet. `gtetrinet-ng-server` (and a game hosted here)
now keeps serving its players when somebody hostile connects: one address can hold at most
8 of the 32 places for connections that have not logged in yet, a connection gets 32 query
commands, a player's messages are read at 100 per second (a flood waits in its own queue
and does not drown the chat or the game of the others) and a player sending more than
that, or not reading what is sent to them, is dropped. Levels from the network are kept
between 0 and 100. A new fuzz test throws half a million mangled messages at every parser
and attacks a running server with random bytes, floods, endless lines and connection spam
while two players keep playing.

## 0.1.12 — 2026-10-16

IPv6. You can type an IPv6 address in "Type an address..." (`[2001:db8::7]:31457`, or a
bare address for the usual port), and server names that only have an IPv6 address work
too. When a name has several addresses, the next one is tried if one does not answer
(IPv4 first, because classic servers check the login against their IPv4 address). A LAN
server (`gtetrinet-ng-server`, or a game hosted here) now takes IPv6 players as well as
IPv4 ones on the same port. Looking up a server name no longer freezes the screen: the
connecting screen says "Looking up ..." until the name server answers, and B cancels it.

## 0.1.11 — 2026-10-16

TetriNET 2 rules. Options → Rules for games here → TetriNET 2 gives games on this machine
the hold piece (right trigger or right stick click, keyboard C or Shift, once per piece) and
the five specials TetriNET 2 added: Immunity (I, 15 seconds in which nothing from others
reaches you), Clear Column (V), Mutate Pieces (M, the next three pieces come out big and
odd), Darkness (D, 10 seconds in which you only see around your piece) and Confusion (F, 10
seconds of reshuffled moves and rotations). The timers show next to your board, an immune
player gets a green frame, and computer players know what to do with the new specials.
The rules only apply between gtetrinet-ng players on a game hosted here (or on
`gtetrinet-ng-server --tn2`); online games on classic servers stay classic, and this is not
compatible with the original TetriNET 2. docs/TN2-PARITY.md lists what TetriNET 2 had and
what is still missing. German translation included. The right trigger no longer doubles
as RB; the left trigger still doubles as LB.

## 0.1.10 — 2026-10-16

An AppImage. Every release now also comes as one file, `gtetrinet-ng-x86_64.AppImage`:
download it, make it executable and open it — nothing to install, no libfuse2 needed, so
it also runs on the Steam Deck. AppImageUpdate and Gear Lever can update it from the
releases. The archive, the Deck installer and the Windows ZIP stay as they were.

## 0.1.9 — 2026-10-16

A server list. "Play online" now opens a list of the servers you played on and three
public TetriNET servers (tetrinet.de, tetrinet.fr, tetrinet.us). Each one is asked in the
background who is there: how many are playing, how many channels it has and how quickly
it answers, and for the chosen server its version and busiest channels. Servers that do
not tell (and those that cannot be reached) say so. Pick one with A or Enter; X (S) asks
again, Y (N) switches between classic and TetriFast, and "Type an address..." at the end
still lets you enter any server. A server goes into the list only once somebody got on
it. gtetrinet-ng's own server now answers these questions too, so other server lists can
show it, and `gtetrinet-ng-server --query HOST` asks a server from the command line.
German translation included.

## 0.1.8 — 2026-10-16

Playing on other TetriNET servers. Every build is now tested against two servers we did
not write, tetrinetx and tetrinet-server: logging in, chat, teams, specials, wins, full
servers and taken names all work there, and several players from one screen can join the
same online game. Neither server knows TetriFast, so choosing it there now says so (press
Y to switch to classic) instead of just "connection closed". If nobody could connect, every
player keeps their seat for the next try. Leaving a tetrinet-server game with several
players at once no longer crashes that server. The lobby no longer opens before a player
who had to take another name is in. German translation included.

## 0.1.7 — 2026-10-16

Computer opponents. In the lobby of a game on this machine, X (S on the keyboard) adds a
computer player to the next free seat and LB (Q) removes one again; RB (E) switches their
strength between Easy, Normal and Hard, and the choice is saved. Computer players move,
clear lines and use specials like everyone else, so one person can now play a full game
alone, and they stay seated from game to game until you leave. They only join games on
this machine, never an online server. German translation included.

## 0.1.6 — 2026-10-16

Sound and rumble. The game now plays short sound effects — a piece landing, one to four
cleared lines, using a special, being hit by one (harmful, helpful and mixed effects each
sound different), topping out and winning — and the controller of the player concerned
rumbles when they are hit, clear four lines, top out or win. Options has two new rows:
Sound effects (Off, Quiet, Normal, Loud) and Controller rumble (On, Off), both saved.
The sounds are generated by the game itself, so there are no audio files.
German translation included.

## 0.1.5 — 2026-10-16

Every player can choose their own name: after joining, press Y on the controller (N on
the keyboard) on the title screen and type it on the on-screen keyboard, or with a real
keyboard. Names are one word of up to 15 characters, are saved per seat P1–P8 and are
what the lobby, the boards and online servers show. Seats without a name of their own
keep following P1's name with a number. German translation included.

## 0.1.4 — 2026-10-15

Controller buttons can be rearranged: Options → Controller buttons lists the eight
in-game actions; pick one, press A and then the button it should use. A button that is
already taken swaps with the old one, Y restores the standard layout, and the choice is
saved for every controller. Movement, Start and the menus stay where they are, and the
keyboard keeps its classic keys. German translation included.

## 0.1.3 — 2026-10-13

German translation of the game: menus, hints, special names and effect labels, status
and connection errors, and the lobby/attack messages. Options (controller X / keyboard S
on the title screen) now holds Movement repeat and Language: Automatic, English or
Deutsch, saved like the repeat preset. The font gained Latin-1 letters (ä ö ü ß and
others); nicknames from classic clients that send Latin-1 now show instead of "?".
Typographic dashes and quotes in the changelog render, and its paragraphs reflow to the
screen width. The changelog text itself stays English. Small fixes: the title's empty
player cards no longer overflow, and the lobby's winner list no longer overlaps the
start prompt with eight players.

## 0.1.2 — 2026-10-12

Steam Deck feedback: clickable desktop installer with install/error dialogs, friendly
GTetrinet NG — TetriNET title and original matching Steam artwork. Existing Steam shortcut
IDs are preserved on rename; shortcut writes still require Steam to be fully closed.
Menus, nicknames and status text reduce font scale before abbreviation; help is shorter
and changelog headings wrap at their actual font size. Both rotation directions are now
explicit in the instructions and covered by live-session controller tests.

German translation, effect colors and a TetriNET 2 feature audit are on the roadmap.
A tester verified one-player play on a physical Deck; eight-controller hardware remains unverified.

## 0.1.1 — 2026-10-11

First modern preview of GTetrinet: SDL2 frontend, keyboard/gamepad input and up to eight
local fields; embedded offline server and standalone LAN server; TetriNET/TetriFast
protocol core, teams, specials and win lists. Linux/Steam Deck and Windows portable builds.
Linux installer checks for updates and shows this changelog after an upgrade.

Still experimental: external-server interoperability and real eight-controller Steam Deck
play need verification. Original GTK2 source and translations remain in legacy/.
