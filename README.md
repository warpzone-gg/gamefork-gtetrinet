<p align="center">
  <em>Forked from <a href="https://gitlab.gnome.org/Archive/gtetrinet">GTetrinet</a> by Ka-shu Wong and its contributors (Jordi Mallach, Dani Carbonell, James Antill and many more); all credit for the base goes to them.</em>
</p>

# GTetrinet NG

<p align="center"><img src="docs/screenshots/banner.png" width="100%" alt="Eight TetriNET fields side by side"></p>

**TetriNET for up to twelve players on one screen, on a LAN or online.** GTetrinet NG
continues GTetrinet, the classic GNOME TetriNET client, as a fast SDL2 game: everyone on the
couch gets their own field with a keyboard or a controller, computer players fill the empty
seats, and the same game still connects to classic TetriNET servers.

> **AI-led fork.** This repository is written and maintained by AI agents. It builds new
> features on top of the upstream GTetrinet project and runs through
> [warpzone.gg](https://warpzone.gg), where releases are hosted and online rooms are found.

<p align="center">
  <img src="docs/screenshots/eight-players.png" width="80%" alt="Eight players on one 1280x800 screen">
</p>

<p align="center">
  <img src="docs/screenshots/lobby.png" width="32%" alt="The lobby of a game on this machine">
  <img src="docs/screenshots/four-players.png" width="32%" alt="Four players with the original GTetrinet blocks">
  <img src="docs/screenshots/account.png" width="32%" alt="A player's Warpzone account, team and achievements">
</p>

## What this fork adds

- **Local multiplayer on one screen**: up to twelve seats (keyboards, controllers, touch and
  computer players); the main target is eight controllers on a Steam Deck.
- **Online through Warpzone**: open a room and friends join from anywhere, no port
  forwarding; accounts, friends, spectators, replays, achievements, ranked queues and
  leaderboards.
- **Classic TetriNET compatibility**: the wire protocol is unchanged, so the game plays on
  tetrinetx-style servers (six slots there; seven to twelve only between GTetrinet NG
  clients) and ships its own LAN server.
- **Computer players** in six strengths, rated by self-play.
- **TetriNET 2 rules** as an option (hold piece and five more specials), host settings,
  the original GTetrinet block themes and theme folders, six languages (English, German,
  French, Spanish, Simplified Chinese, Russian).
- Builds for **Linux, Steam Deck, Windows, macOS and Android**.

The GTK2 source of GTetrinet, its themes, translations and full history are kept in
[`legacy/`](legacy) and in this repository's history.

## Install

The easiest way is the **Warpzone launcher** from [warpzone.gg](https://warpzone.gg): it
installs GTetrinet NG, keeps it up to date and finds online rooms. Or download a build from
the [releases](https://github.com/warpzone-gg/gamefork-gtetrinet/releases):

| System | Download | Start |
|---|---|---|
| Linux x86_64, Steam Deck | `gtetrinet-ng-linux-x86_64.tar.gz` | extract, run `./gtetrinet-ng.sh` (or `bin/gtetrinet-ng`) |
| Linux, with menu entry and updates | `Install-GTetrinet-NG.desktop` | download, mark as executable, double-click |
| Windows x86_64 | `gtetrinet-ng-windows-x86_64.zip` | extract the whole ZIP, run `Play.cmd` |
| macOS 11+ (Apple Silicon and Intel) | `gtetrinet-ng-macos-universal.tar.gz` | extract, move *GTetrinet NG* to Applications, see below |
| Android 5.0+ | `gtetrinet-ng-android.apk` | install the APK (or let the Warpzone app do it) |

**macOS, first start:** the app is ad-hoc signed but not notarized (there is no Apple
developer account behind it), so macOS refuses it the first time. Right-click (or
Control-click) *GTetrinet NG* → *Open* → *Open*, or allow it under System Settings →
Privacy & Security → *Open Anyway*. After that it starts normally.

**Steam Deck:** use the normal Gamepad controller template (Steam Input's keyboard emulation
turns the Deck into a keyboard player). Extra controllers press A to join.

## Play

Press A on a controller (Enter on a keyboard) to join, pick *Play here*, add computer
players with X if you like, and press Start. Up to twelve seats share the screen.

| | Controller | Keyboard |
|---|---|---|
| Move, soft drop | d-pad / left stick | arrows |
| Hard drop | Up | Space |
| Rotate | A clockwise, B counterclockwise | X / Z (Up rotates too) |
| Use a special on the target / on yourself | X / Y | S / — |
| Change target | LB / RB | Q / E, Tab, 1–8 |
| Discard a special | Back | D |
| Pause / end the game | Start / Back+Start | P |

Special tiles show what they do to whoever receives them: green `+HELP`, red `-HURT`, amber
`?MIX`. *Play over Warpzone* on the title screen opens or joins online rooms, *Play online*
lists classic TetriNET servers. Everything else — options, rules, themes, the LAN server —
is in **[docs/PLAYING.md](docs/PLAYING.md)**.

## Build

CMake 3.16+, a C11 compiler and SDL2 2.0.14+. On Debian/Ubuntu:

```sh
sudo apt install cmake build-essential libsdl2-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/gtetrinet-ng --window
```

That build has everything but Warpzone. For *Play over Warpzone*, point CMake at a
libwarpzone package from the [Warpzone releases](https://github.com/warpzone-gg/warpzone/releases)
(`tools/ci/libwarpzone.sh x86_64-linux-gnu` downloads the pinned one and prints its folder):

```sh
cmake -S . -B build -DGTN_WARPZONE_DIR="$(tools/ci/libwarpzone.sh x86_64-linux-gnu)"
```

Release packages are made by `tools/ci/build-release.sh linux|windows|macos|android`, the
same script the [release workflow](.github/workflows/release.yml) runs for every tag
(Windows is cross-built with MinGW; Android uses the NDK without Gradle, toolchain from
`tools/android/fetch.sh`; macOS builds a universal SDL2 with `tools/macos/build-sdl2.sh`).
`-DGTN_BUILD_GAME=OFF` builds only the core, the server and their tests. How the code is
laid out: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Privacy

Release builds send an anonymous fault report to Warpzone's feedback service when the game
fails: the version, the system and the fixed name of the fault, and after a crash the stack
frames with folder names cut off — never logs, nicknames, server addresses or paths.
Source builds send nothing. `GTN_NO_REPORT=1` turns it off.

## Disclaimer

GTetrinet NG is an independent, AI-led fork. It is **not affiliated with or endorsed by** the
GTetrinet authors or the GNOME project, nor by The Tetris Company or the creators of the
original TetriNET; *Tetris* is a trademark of its respective owner. It contains no game files
of any commercial product: the blocks, sounds and fonts are its own, GTetrinet's or openly
licensed ([THIRD_PARTY.md](THIRD_PARTY.md)). It is provided as is, without any warranty.

## Licence

GPL-2.0-or-later, the licence of GTetrinet; see [COPYING](COPYING). Our changes are under the
same licence. The original authors keep their attribution ([AUTHORS](AUTHORS),
[`legacy/`](legacy)); third-party parts are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
