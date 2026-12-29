<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/vitamoon-logo-dark.svg">
    <img src="docs/assets/vitamoon-logo-light.svg" alt="VitaMoon" width="300">
  </picture>

  <h3>Moonlight game streaming for the PS Vita, built for a smooth picture over Wi-Fi</h3>

  [![Build](https://img.shields.io/github/actions/workflow/status/LouisF37/VitaMoon/cmake-psvita.yml?branch=main&label=build)](../../actions)
  [![Release](https://img.shields.io/github/v/release/LouisF37/VitaMoon?label=release)](../../releases/latest)
  [![Platform](https://img.shields.io/badge/platform-PS%20Vita%20%7C%20PS%20TV-1B4A8F)](#requirements)
  [![License: GPL v3](https://img.shields.io/badge/license-GPLv3-blue.svg)](LICENSE)
</div>

---

VitaMoon is a [Moonlight](https://moonlight-stream.org) client for the PS Vita and PS TV: it plays the
games of a PC running [Sunshine](https://github.com/LizardByte/Sunshine) on the Vita, at home or
over the Internet.

It started in November 2026 from vita-moonlight 0.13.2 ([origins](#origins)) and has since reworked the way
to the screen, the interface and the measuring tools: a picture now takes about **41 ms** to cross the Vita
with the smooth display, instead of 97 in version 1.0.0
([how it was measured](docs/HISTORY.md#the-delay-on-the-vitas-side)).

## Which version?

| | |
|---|---|
| **To play** | [2.0.0-rc.4](../../releases/tag/v2.0.0-rc.4), the version candidate of 2.0, played on a Vita since 27 December: a new interface, and 2 gaps in the sound in two hours. The last final version is [1.5.0](../../releases/tag/v1.5.0) |
| **To try what is coming** | [2.1.0-beta.2](../../releases/tag/v2.1.0-beta.2): it updates itself for good, starts games sooner, and has menus in two layouts. Checked on a PC, not on a Vita yet: keep the file of the version you play with, you can go back to it |
| **To follow the project** | [the journey](docs/HISTORY.md), every version since the first, what it brought and what its tests showed · [en français](docs/HISTORIQUE.md) |
| **To use it** | [the guide](docs/GUIDE.md) · [en français](docs/GUIDE-FR.md) |
| **To find a document** | [docs/](docs/README.md): guides, history, tests, design, building |

## Screenshots

<div align="center">
  <img src="docs/screenshots/games.png" alt="Games: the last game one press away, then all the games, favourites first" width="48%"/>
  <img src="docs/screenshots/sessions.png" alt="Sessions: how good the connection was, where it was cut, and what to try" width="48%"/>
  <img src="docs/screenshots/pc.png" alt="PC: the state of each PC, its address, its last connection test" width="48%"/>
  <img src="docs/screenshots/settings.png" alt="Settings: each value explained, the recommended one marked" width="48%"/>
  <img src="docs/screenshots/connection-test.png" alt="Adding a PC in three steps: find, pair, test the connection" width="48%"/>
  <img src="docs/screenshots/start.png" alt="Starting a game: four steps, and the moon that fills with them" width="48%"/>
  <img src="docs/screenshots/in-game-menu.png" alt="The in-game menu over the game" width="48%"/>
  <img src="docs/screenshots/game-options.png" alt="The options of a game: favourite, its own display and bitrate" width="48%"/>
  <img src="docs/screenshots/report.png" alt="The report of a session goes to a phone through a QR code" width="48%"/>
  <img src="docs/screenshots/update.png" alt="VitaMoon updates itself: what is new, then the download and the installation" width="48%"/>
  <img src="docs/screenshots/plain-games.png" alt="The plain layout: the sections as tabs, twelve covers at once" width="48%"/>
  <img src="docs/screenshots/plain-sessions.png" alt="The plain layout: one frame only, the one of what is selected" width="48%"/>
  <img src="docs/screenshots/themes.png" alt="The five colour themes: Eclipse, Night, Dawn, Aurora, Twilight" width="97%"/>
</div>

<sub>Version 2.1.0-beta.1, rendered on a PC by `tools/ui-preview` with sample data: the names, addresses and
figures are not real measurements, and the covers are drawn for the occasion.</sub>

## Features

- **Two displays**: *Smooth*, one picture for each refresh of the screen, drawn just in time; *Lowest
  latency*, the newest picture at once. Chosen for all the games, or for one of them.
- **Built for the Vita's Wi-Fi**: waits a moment for late packets instead of freezing the picture, decodes
  away from the network, spreads the work over the three cores, asks again for what is lost, and says when the
  Vita's own settings get in the way.
- **Sound with little delay**, in small blocks, with a reserve that follows what the link asked for in the last quarter
  of an hour.
- **A guided first launch**: find the PC, pair with it, test the connection.
- **At home and away**: two addresses and two bitrates for each PC, and VitaMoon notices when to change. The PC
  is woken up when a game is started.
- **A game that survives the Wi-Fi**: the stream comes back by itself after a drop or a sleep of the Vita, into
  the same game; a picture that stops is asked for again.
- **Sessions**: each time played has its rating, its cuts and one piece of advice, applied with one button when it is a
  lower bitrate. Its report goes to a phone through a QR code, without anything private in it.
- **Updates from the app**: what is new, the download, its check and the installation, in *Help > About*.
- **An in-game menu**, with the buttons or three fingers: display, statistics, keyboard, restart of the
  connection, pause, quit.
- **Controls**: Xbox or PlayStation controller, rear pad for L2 R2 L3 R3, front screen as a PlayStation touch
  pad, mouse or pen tablet, shortcuts in the corners, motion sensors, keyboard that types text whatever the PC's
  layout, buttons of your own for all the games or for one.
- **One interface**: five sections, the same buttons everywhere, everything also by touch, in English, French
  and Spanish, in two layouts and two sizes of text, with five colour themes under a sky that turns.
- **What to look at when something is wrong**: statistics for each stream (one line a second and a summary with
  percentiles), a log of each run, and tools that measure the delay from a press to its picture.

## Requirements

- A PS Vita or PS TV that can install homebrew `.vpk` files (VitaShell).
- A PC running [Sunshine](https://github.com/LizardByte/Sunshine), on the same network as the Vita.
- For the best picture: a strong 2.4 GHz signal near the Vita, Wi-Fi power saving off on the Vita
  (*Settings > Power Save Settings*) and Bluetooth off if no Bluetooth device is used.

## Install

1. Download `vitamoon-v<version>.vpk` from the page of a version ([which one](#which-version)).
2. Copy it to the Vita and install it with VitaShell.

VitaMoon has its own title ID (`VMOON0001`) and data folder (`ux0:data/vitamoon`): it installs next
to Moonlight without changing it, so both can be compared. A PC paired with Moonlight must be paired
again with VitaMoon.

**Coming from Lune 1.0.0-beta.1?** On its first start VitaMoon moves `ux0:data/lune` to
`ux0:data/vitamoon`: the paired PCs, the settings, the statistics and the logs follow. The old *Lune*
bubble can then be deleted.

## First-time setup

1. Start Sunshine on the PC.
2. On the Vita, VitaMoon looks for the PCs of the network: choose yours, or type its address.
3. The Vita shows a 4-digit code and the address of Sunshine's web page
   (`https://<PC address>:47990`, **PIN** tab): type the code there. The Vita is listed in Sunshine
   under its own nickname.
4. VitaMoon tests the connection and says whether it is good enough. Choose a game and press ✕.

Sunshine only publishes *Desktop* and *Steam Big Picture* at first: [add your
games](docs/GUIDE.md#adding-your-games-to-sunshine) to it, by hand or all at once.

## Controls

| In the menus | |
|---|---|
| Arrows | move |
| ✕ · ○ · △ | open · go back · options of what is selected |
| L, R | change tab; in the plain layout, change section |
| Touch | select, then open |

| In a game | |
|---|---|
| **L + R + SELECT**, or three fingers on the screen | in-game menu |
| **START + L + R** | pause: back to the menus, the game stays open on the PC |
| **START + Left** | keyboard |
| **PS** | sent to the PC; two quick presses: the Vita's home screen |
| Rear pad | L2 and R2 at the top, L3 and R3 below |
| Front screen | mouse, PlayStation touch pad or pen tablet; corners as extra buttons |

Every option, the rating of the sessions, playing away and what to do when something is wrong:
**[docs/GUIDE.md](docs/GUIDE.md)**, en français : **[docs/GUIDE-FR.md](docs/GUIDE-FR.md)**.

## Getting help

- The simplest: *Sessions*, △ on the session, *Report on a phone*. The phone reads the QR code and downloads one file,
  figures and log, without any address or name of a PC: the one to attach to a bug report.
- Each stream writes `ux0:data/vitamoon/stats/session-<date>.csv` and `.txt` (the last 100 streams are
  kept): the files to attach to a bug report. The `.txt` ends with the log of the stream.
- Every run writes its log, `ux0:data/vitamoon/logs/vitamoon-<date>.log` (the last 100 runs are
  kept): attach the one of the run with the problem. *Settings > Advanced > Detailed log* adds every
  detail line. The Internet address of your box is cut in both (since 1.7.0-beta.2), so they can be shared.
- A crash leaves `ux0:data/psp2core-*.psp2dmp`; `tools/dev/crash-dump.sh` decodes it with the symbols of the
  version (`.elf.xz`, on its page).
- Bugs and ideas: [Issues](../../issues).

## How it works

- [docs/design/architecture.md](docs/design/architecture.md): modules, threads and cores.
- [docs/design/streaming.md](docs/design/streaming.md): video, display modes, audio, network.
- [docs/design/performance.md](docs/design/performance.md): every performance change, its source and
  whether it was measured.
- [docs/design/hardware.md](docs/design/hardware.md): the Vita's chips and what is left to gain from them.
- [docs/design/forks.md](docs/design/forks.md): the other Vita Moonlight forks and what was taken.

## Building

```sh
export VITASDK=/usr/local/vitasdk        # with the packages listed in docs/BUILDING.md
cmake -S . -B build && cmake --build build -j
```

The VPK is `build/vitamoon.vpk`. Every push is built by GitHub Actions. Details, PC tests and the
interface preview: [docs/BUILDING.md](docs/BUILDING.md) and [docs/TESTING.md](docs/TESTING.md).

## Origins

VitaMoon is its own project. It started from **vita-moonlight 0.13.2**, the PS Vita port of
[Moonlight Embedded](https://github.com/moonlight-stream/moonlight-embedded) (Iwan Timmer) maintained
at [xyzz/vita-moonlight](https://github.com/xyzz/vita-moonlight), as released by AorsiniYT in November
2025 (commit `984603b`). That code is kept unchanged in the branch
[`legacy/vita-moonlight-0.13.2`](../../tree/legacy/vita-moonlight-0.13.2), and the history of both
projects is in the git log. Everything since is VitaMoon's (named *Lune* for its first beta): [the
journey](docs/HISTORY.md) tells it, [CHANGELOG.md](CHANGELOG.md) details it, and [docs/design/forks.md](docs/design/forks.md) says what came
from the other Vita forks.

## Credits

- [xyzz/vita-moonlight](https://github.com/xyzz/vita-moonlight) and its contributors (the Vita port of
  [Moonlight Embedded](https://github.com/moonlight-stream/moonlight-embedded) by Iwan Timmer), with
  AorsiniYT's touch, pairing and host management work.
- [moonlight-common-c](https://github.com/moonlight-stream/moonlight-common-c) (streaming protocol) and
  [nanors](https://github.com/sleepybishop/nanors) (error correction).
- Performance work and measurements from
  [dubleyu/vita-moonlight-relay](https://github.com/dubleyu/vita-moonlight-relay) and
  [juanjsebgarcia/vita-moonlight](https://github.com/juanjsebgarcia/vita-moonlight); ideas from
  [VitaRPS5](https://github.com/mauricio-gg/vitaki-vitarps5),
  [alex4580/vita-moonlight](https://github.com/alex4580/vita-moonlight) and
  [NowaLone/vita-moonlight](https://github.com/NowaLone/vita-moonlight). Details in
  [docs/design/forks.md](docs/design/forks.md).
- Interface fonts Inter and Poppins (SIL Open Font License 1.1, `assets/LICENSE.Inter`,
  `assets/LICENSE.Poppins`), cut down to the characters VitaMoon can meet by `tools/art/make_fonts.py`;
  icons of Font Awesome 4 and Material Design Icons (`assets/LICENSE.icons`), taken from a Nerd Font by
  `tools/art/make_icons.py`. The logo, the LiveArea images, the waiting moon and the GitHub preview are drawn by
  `tools/art/make_brand.py` (wordmark in Poppins), the menu backgrounds by `tools/make_background.py`.

Developed by [LouisF37](https://github.com/LouisF37) with the help of
[Claude Code](https://claude.com/claude-code).

## License

[GPL-3.0](LICENSE), like Moonlight Embedded and vita-moonlight.
