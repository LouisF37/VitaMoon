# The VitaMoon guide

VitaMoon shows on the PS Vita the games of a PC running [Sunshine](https://app.lizardbyte.dev/Sunshine), at home
or over the Internet. This guide describes version **2.0.0-rc.4** (27 December 2026). The version installed is
shown at the bottom left when the menu is selected, and in *Help > About*.

En français : [GUIDE-FR.md](GUIDE-FR.md) · The journey, version after version: [HISTORY.md](HISTORY.md)

- [Install](#install) · [First launch](#first-launch) · [Adding your games](#adding-your-games-to-sunshine)
- [The buttons](#the-buttons) · [The five sections](#the-five-sections) · [During a game](#during-a-game)
- [Settings](#settings) · [Playing away from home](#playing-away-from-home) · [When something is wrong](#when-something-is-wrong)

## Install

1. Download `vitamoon-v<version>.vpk` from the page of the version you choose, under
   [Releases](https://github.com/LouisF37/VitaMoon/releases). The [README](../README.md#which-version) says which one.
2. Copy it to the Vita and install it with VitaShell.

VitaMoon has its own bubble and its own folder (`ux0:data/vitamoon`): it installs next to Moonlight without
touching it. An update installs over the version you have: PCs, settings, favourites and sessions stay.

**The next updates** are made from VitaMoon: *Help > About > Look for an update*. It says what the new version brings,
downloads it, checks it, installs it and opens again. If it is interrupted, it finishes at the next start; at worst the
file waits in `ux0:data/vitamoon/update` for VitaShell. *Settings > Advanced > New versions* chooses between final
versions, betas too, or none.

**Going back to a version before 2.0.** Install it over this one with VitaShell: the PCs stay paired, and the settings
that both versions have stay. Keep the `.vpk` file of the version you play with for that. One exception: 2.0.0-beta.1
to rc.1 encrypted the pairing key, which earlier versions cannot read. Install 2.0.0-rc.2 or a later one then, and open
each PC once in it; it puts the key back as it was.

**Do not give the whole `ux0:data/vitamoon` folder to anyone**: it holds the key with which the Vita connects to your
PCs. The report of a session (*Sessions*, △) does not have it.

## First launch

Install [Sunshine](https://app.lizardbyte.dev/Sunshine) on the PC (free) and leave it running. On the Vita,
VitaMoon takes you through three steps:

1. **Find.** VitaMoon looks for the PCs of your network. Choose yours, or type its address (with a port if
   Sunshine does not use its own: `192.168.1.20:48989`).
2. **Pair.** The Vita shows a code of four digits. On the PC, open the address it gives
   (`https://<address of the PC>:47990`), *PIN* tab, and type the code. Once is enough. If you cancel, Sunshine
   keeps the request for 5 minutes: remove it on its PIN page before trying again.
3. **Test.** In two seconds VitaMoon measures the way to the PC, how regular it is and the Wi-Fi signal, says
   whether you can play, and offers a lower bitrate if the connection is short.

![The connection test](screenshots/connection-test.png)

## Adding your games to Sunshine

VitaMoon shows the applications Sunshine publishes. At first there are only two, *Desktop* and *Steam Big
Picture*. For each game, once, on the PC:

1. Sunshine's page (`https://localhost:47990`) > *Applications* > *Add New*;
2. the name of the game; in *Detached Commands*, `steam://rungameid/` followed by the number of the game (the
   one in the address of its Steam page);
3. *Find Cover* for its cover, then *Save*.

The game shows up in the Games section by itself. The script
[tools/sunshine-import.ps1](../tools/sunshine-import.ps1) does it at once for every Steam game installed. In
a PowerShell run as administrator, from the script's folder:

```
powershell -ExecutionPolicy Bypass -File .\sunshine-import.ps1 -DryRun
powershell -ExecutionPolicy Bypass -File .\sunshine-import.ps1
```

`-DryRun` shows what would be added without writing anything. For PS1 games with DuckStation, add
`-DuckStationExe "C:\path\duckstation.exe" -Ps1Folder "D:\PS1"`.

## The buttons

The same on every screen, and shown at the bottom:

| Button | What it does |
|---|---|
| Arrows | move, nothing else |
| ✕ | open, choose |
| ○ | go back; from a section, go to the menu |
| △ | the options of what is selected |
| □ | in Sessions, lower the bitrate of the game when the session suggests it |
| L, R | change tab (Settings) |

Everything works with a finger too: a first touch selects, a second one opens; the menu, the tabs and the
buttons act at once; the hints at the bottom can be touched as well.

## The five sections

**Games.** The large card goes on with the last game, or with the one open on the PC. Below, all the games:
favourites first, then the last played. The label at the top right says which PC is in use and whether it
answers. The games stay on screen when the PC is off: starting one wakes it up. △ on a game: favourite, display
and bitrate **for this game only**, its sessions, hide it, or quit it if it is open. A hidden game stays on the PC and
keeps its sessions; it comes back to the list from *PC*, △, *Hidden games*.

![The games](screenshots/games.png)

**PC.** Your PCs and their state, with the address, the connection, the wake-up and the last test on the right.
△: wake the PC up, test the connection, switch between *At home* and *Away*, change the address, rename, forget.

**Sessions.** Each time you played, with a simple rating (*Good*, *Average*, *Poor*), its cuts along a line (half
as tall: the sound only), the figures, and what to try. Two sessions of the same game less than three minutes apart count as one.

![A session](screenshots/sessions.png)

The rating comes from what is seen: the times the picture stopped for 0.3 seconds or more, how long they lasted
in all, and how many of the pictures expected were shown.

When the network spoiled the last session of a game, **□ lowers its bitrate** by about a quarter; the other games keep
theirs. △ > *Report on a phone* shows a QR code: the phone, on the same Wi-Fi, downloads the figures and the log of the
session in one file, from which the addresses and the names of the PCs have been taken out. It is the file to attach
when you report a problem.

**Settings** and **Help**: see below for the first; the help has six topics, with the state of the Vita's own
settings that get in the way of the Wi-Fi.

## During a game

| Do this | To |
|---|---|
| **L + R + SELECT**, or **three fingers** on the screen | open the in-game menu |
| **START + L + R** | pause: back to the menus, the game stays open on the PC |
| **START + left** | open the keyboard |
| **PS** | send it to the PC (Steam's menu, for example); two quick presses: the Vita's home screen |

**The in-game menu**: resume, change the display, the statistics, the keyboard, restart the connection when the
picture has gone wrong, pause, quit the game (two presses). The game goes on behind it but receives nothing while
the menu is open.

**If the connection drops**, VitaMoon waits a minute for the Wi-Fi to come back and returns to the game by itself;
the game kept running on the PC. ○ cancels.

**A finger keeps its zone.** On the rear pad and in the corners of the screen, a finger that slides keeps the
button it was put down on until it is lifted.

## Settings

Each setting says what it does. *Recommended* marks the value the tests chose: there is nothing to change to
begin with.

![The settings](screenshots/settings.png)

| Tab | What is in it |
|---|---|
| **General** | connection (At home or Away), language, statistics on screen (Off, Light, Full), connection warning, automatic reconnection |
| **Picture** | display, resolution, pictures a second, bitrate, go on after a loss, fill the screen |
| **Controls** | controller the PC sees, touch screen, rear touch pad, corner shortcuts, motion sensors, keyboard |
| **Look** | theme, text size, stars, sky, transitions, menu sounds, confirm with circle |
| **Advanced** | what to touch only for a precise reason: sound, packets, the PC's screen, swapped buttons, button file, PS button, edges of the rear pad, detailed log, new versions |

**The display** is the one choice that really changes the game:

| | What it does | Delay on the Vita |
|---|---|---|
| **Smooth** (recommended) | keeps one picture in reserve, which hides the hesitations of the Wi-Fi | 41 ms |
| **Lowest latency** | shows the last picture received at once; a little less regular | 5 to 13 ms less |

**The bitrate** sets itself: 8 Mbps at home in 960 x 544, 6 Mbps away. **The resolution** 960 x 544 is the one
of the Vita's screen: larger is not sharper, and costs delay.

**The text size** changes every text, in the menus and over the game. *Normal* shows more at once, *Large* is read from
further away.

**Go on after a loss** is new and has not been tried on a Vita yet: when a picture is lost the game goes on,
damaged for a moment, instead of stopping.

Some settings only count when a game starts. If you change them during a pause, VitaMoon offers to restart the
stream when you resume; the game itself does not stop.

## Playing away from home

**At home, before leaving:**

1. open Sunshine's ports on the box, to the PC: TCP 47984, 47989, 48010 and UDP 47998 to 48000. Never 47990,
   its settings page;
2. play once: VitaMoon keeps the Internet address of the box;
3. set the PC so that it does not go to sleep: it cannot be woken up from the Internet.

**Away:** when the PC only answers over the Internet, VitaMoon offers to switch to *Away* (and back to *At home*
on your return). It is also in *Settings > General > Connection*. Each connection has its own address and
bitrate. Count about 450 MB an hour for each Mbps.

A name (dynamic DNS) or a port is typed in the options of the PC, with the Away connection. The home address and
the Internet address are kept apart: changing one does not touch the other.

## When something is wrong

| What you see | What to try |
|---|---|
| Stutter or stops | look at the session: it says whether it was the signal, the way or the PC. On the Vita, *Settings > Power Save Settings*: turn the Wi-Fi power save off. Turn Bluetooth off if nothing uses it. The Vita only knows 2.4 GHz: play close to the box, on a quiet channel |
| Delay | the *Lowest latency* display; the PC connected to the box with a cable |
| Crackling sound | *Settings > Advanced > Low-latency sound*: Off |
| The PC does not show up | is Sunshine running? the same network? otherwise, type its address |
| "The PC could not start the game" | look at the PC: a window is often waiting for an answer |
| "The stream could not start" | the PC's firewall, or the ports of the box when away |
| No controller on the PC | install ViGEmBus, and choose it in Sunshine, *Input* |

To report a problem: [Getting help](../README.md#getting-help) says which files to attach.
