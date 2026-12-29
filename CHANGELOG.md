# Changelog

The full notes of every version, betas included, newest first. For the story in short (what each version
brought, what its tests showed, what that led to), see [docs/HISTORY.md](docs/HISTORY.md), or
[docs/HISTORIQUE.md](docs/HISTORIQUE.md) in French.

Versions follow [Semantic Versioning](https://semver.org); milestones are named after the phases of the
moon ([docs/RELEASING.md](docs/RELEASING.md)). Notes are kept as they were written: names and paths are
those of their time.

<!-- versions -->
- **2.1** "Pleine Lune": [2.1.0-beta.2](#210-beta2-pleine-lune-2026-12-29), [2.1.0-beta.1](#210-beta1-pleine-lune-2026-12-29)
- **2.0** "Pleine Lune": [2.0.0-rc.4](#200-rc4-pleine-lune-2026-12-27), [2.0.0-rc.3](#200-rc3-pleine-lune-2026-12-26), [2.0.0-rc.2](#200-rc2-pleine-lune-2026-12-25), [2.0.0-rc.1](#200-rc1-pleine-lune-2026-12-25), [2.0.0-beta.2](#200-beta2-pleine-lune-2026-12-25), [2.0.0-beta.1](#200-beta1-pleine-lune-2026-12-25)
- **1.7** "Premier Quartier": [1.7.0-rc.1](#170-rc1-premier-quartier-2026-12-22), [1.7.0-beta.4](#170-beta4-premier-quartier-2026-12-13), [1.7.0-beta.3](#170-beta3-premier-quartier-2026-12-13), [1.7.0-beta.2](#170-beta2-premier-quartier-2026-12-12), [1.7.0-beta.1](#170-beta1-premier-quartier-2026-12-11)
- **1.6** "Premier Croissant": [1.6.0-beta.4](#160-beta4-premier-croissant-2026-12-06), [1.6.0-beta.3](#160-beta3-premier-croissant-2026-11-28), [1.6.0-beta.2](#160-beta2-premier-croissant-2026-11-22), [1.6.0-beta.1](#160-beta1-premier-croissant-2026-11-22)
- **1.5** "Premier Croissant": [1.5.0](#150-premier-croissant-2026-11-22)
- **1.1** "Premier Croissant": [1.1.0-beta.4](#110-beta4-premier-croissant-2026-11-19), [1.1.0-beta.3](#110-beta3-premier-croissant-2026-11-18), [1.1.0-beta.2](#110-beta2-premier-croissant-2026-11-17), [1.1.0-beta.1](#110-beta1-premier-croissant-2026-11-17)
- **1.0** "Nouvelle Lune": [1.0.0](#100-nouvelle-lune-2026-11-17), [1.0.0-beta.11](#100-beta11-nouvelle-lune-2026-11-16), [1.0.0-beta.10](#100-beta10-nouvelle-lune-2026-11-16), [1.0.0-beta.9](#100-beta9-nouvelle-lune-2026-11-16), [1.0.0-beta.8](#100-beta8-nouvelle-lune-2026-11-16), [1.0.0-beta.7](#100-beta7-nouvelle-lune-2026-11-16), [1.0.0-beta.6](#100-beta6-nouvelle-lune-2026-11-16), [1.0.0-beta.5](#100-beta5-nouvelle-lune-2026-11-16), [1.0.0-beta.4](#100-beta4-nouvelle-lune-2026-11-16), [1.0.0-beta.3](#100-beta3-nouvelle-lune-2026-11-16), [1.0.0-beta.2](#100-beta2-nouvelle-lune-2026-11-16), [1.0.0-beta.1](#100-beta1-nouvelle-lune-2026-11-15)
<!-- /versions -->

## 2.1.0-beta.2 "Pleine Lune" (2026-12-29)

2.1.0-beta.1 without the fault found in it on the day it was published, before it was played. **Install this one, with
VitaShell, over rc.4 or over beta.1**; what is new since rc.4 is in the notes of
[2.1.0-beta.1](#210-beta1-pleine-lune-2026-12-29). Checked on a PC only.

- **The stream started again for nothing.** The new watch for a picture that stops reads, ten times a second, how long ago
  the last picture was shown. The time of that picture was kept one millisecond too late half of the time; read within that
  millisecond, it was in the future, and the difference came out as 49 days without a picture. In 200 games of 20 minutes
  played on a PC, the stream started again 1.4 times a game without any reason, the first time after about 15 seconds, and
  the PC was asked for some fifty whole pictures nobody needed. Now: none.
- **Why no test saw it**: the watch and the display were tested apart, and the tests of the menus answered in the place of
  the display. Two tests now join them: 200 games on the real sums, and the display of the game itself with its statistics,
  in real time, over a model of the screen, the graphics chip and the decoder. The second one also runs the direct display
  and the decoder's signal, which nothing had run before.

## 2.1.0-beta.1 "Pleine Lune" (2026-12-29)

**Do not install this one**: it can start the stream again for nothing, a few times an hour. Take
[2.1.0-beta.2](#210-beta2-pleine-lune-2026-12-29), which has everything written here without that fault.

Everything that was left on the list before a final version, in one beta: an update that installs itself for real, a
picture that comes back when it stops, a quicker start, menus in two layouts, and three things on trial, off by default.
**To install with VitaShell over rc.4**, whose own update cannot do it; the next versions come from the app. The PCs stay
paired, the settings stay, and rc.4 reads the settings of this one if you go back. Checked on a PC only.

### The update from the app

- **No more "the card is full" with 23 GB free.** The room left was asked for in a way that the Vita answers wrongly. The
  screen now says how much there is, and never stops for a room it cannot read.
- **It can be installed.** A step was missing: a running app must let go of its own folder before its files are replaced.
  Each file is read again once in place.
- **The version you had comes back** if the new one does not reach its first screen in two starts, or if you stop in the
  middle.

### Playing

- **A picture that stops while the connection holds**: a whole one is asked for after 4 s, then the stream starts again,
  once, after 10 s. Until now only a sign told of it.
- **The battery** is said over the game at 15 % and at 5 %.
- **L + R + SELECT** is recalled at the first game after the installation, once. It stays in *Help > During the game*.
- **Triangle alone.** It also sent a click of the touch pad, *Share* and the four paddles of a controller: its number
  overflowed in the message to the PC. In the code since the first version.
- **Buttons** (*Settings > Controls*): what each button of the Vita sends, for all the games or for one (△ on the game).
  Swapping L and R with the rear pad is now one of the layouts; the button file still works when it is set.
- **Dead zone of the sticks**, for a stick that moves the game by itself. None by default.
- **Louder sound** (*General*): 125 or 150 %. The loudest moments are held back instead of being cut flat. Off by default.
- The motion sensors sent half of the movement: right scale now, and the direction of the accelerometer.

### Starting a game

- **Quicker**: what the PC said in the last 30 seconds is used instead of asking again.
- **A PC that does not answer**: VitaMoon says what it knows, no Wi-Fi on the Vita, a PC that is on without Sunshine, or
  nothing back. A game left open on the PC that stands in the way can be quit from the message.
- The Vita no longer goes to sleep while it waits for the PC or for the connection.

### Away

- **Automatic bitrate: 8 Mb/s** instead of 6, as at home. At 6 the picture was at its limit six times out of ten.
- **Each Wi-Fi keeps the bitrate you chose on it.** Its name is written nowhere.

### Sessions

- The battery used, the time from the press to the first picture, and a word when the bitrate held the picture back.
- They follow a PC that is renamed.

### Menus

- **Two layouts** (*Settings > Look > Layout*). *Classic*, as before. *Plain*: the sections as tabs that L and R turn from
  everywhere, 12 covers at once, a single frame, the one of what is selected. It changes at once.
- Letters and stars are drawn together: far fewer orders to the graphics chip.

### On trial, off by default (*Settings > Advanced*)

- **Decoder's signal**: the decoder says when a picture is ready instead of being asked every half millisecond. About
  0.6 ms expected.
- **Direct display**: in *Smooth*, the decoder's picture goes to the screen without the graphics chip. About 5 ms expected,
  from replays. **Not known: whether a picture can show cut in two.** Not used while something is written over the game,
  statistics included.
- **Test an option**: 3 minutes without it, 3 with it, 3 without, then a verdict that leaves aside what changes by itself.
- If the Vita refuses one of the two, the game goes on without it; if a game ends badly with one, they are turned off.

### Under the bonnet

- **Tasks at rest** (*Advanced*, on): five tasks each woke up 2,000 times a second for nothing. They now sleep until there is
  something to do. No change in the delay; less work for the processor. To turn off if a game freezes.
- The sound's last step is done four samples at a time: the same sound, to the bit.
- `stats/starts.csv`: one line a start, to see whether some of them give a longer delay than others.

### Corrected

- A very long bitrate typed by hand could close VitaMoon.

What was checked, and what to look at on the Vita: [docs/design/tests-2.1.md](docs/design/tests-2.1.md).

## 2.0.0-rc.4 "Pleine Lune" (2026-12-27)

What the first sessions and the first photos of 2.0 on a Vita showed: a sound that broke up every ten minutes, and screens
that were not quite as they had been drawn. **To install in place of rc.3**; the PCs stay paired, the settings stay.

### The sound

- **Far fewer gaps.** Every ten minutes, for some ten seconds, the network holds the sound up about 45 times. VitaMoon now
  keeps enough of it ahead: what the last quarter of an hour asked for, up to 80 ms instead of 50. On the packets of
  recorded sessions: 55 gaps in ten minutes become 9, and 29 become 1. It is automatic, there is nothing to set. The
  picture is not delayed.
- **The gaps that are left are softer**: the sound fades instead of stopping dead.

### The screens

- **The outlines show.** Those of the cards, the switches, the battery, the L and R keys had never shown on a Vita.
- **Lists stop at a whole row**, at the height of the card beside them, further from the hints at the bottom.
- **The card on the right is as tall as its text**, and lets the sky and the moon through.
- **The hints at the bottom no longer move** from one row to the next: *Change* for every setting, L and R only beside the
  tabs, an occasional one last.
- The scroll bar stands halfway between the list and the card. The name of the section, already in the menu, is no longer
  repeated above it.
- **Text size**: *Large* enlarges every text, in the menus and over the game. It changed the small ones only, by so little
  that it could not be seen. *Normal* is the size of rc.3 on a Vita, and the one used after the update.

### Sessions

- **Gaps in the sound** have their own line, and their marks on the timeline, half as tall as those of the picture. A session
  with a good picture and a sound that broke up is no longer said to have *nothing to report*.
- The time played in the last 30 days shows once the list is 30 days old: until then it was the time of all the sessions.

### Removed

- **The Paced display.** Measured once, it was no smoother than *Smooth*, with as much delay. *(Corrected on 29 December: over
  all the sessions it was a little more regular than* Smooth*, for 11 to 23 ms more delay. It stays removed.)* A game or a setting that had it takes
  *Smooth*. The column `pace_delay_us` of the statistics stays, always 0.

### Texts

- *Full speed* said it was "for more battery": it uses more. The keyboard's layouts and the displays are described without
  figures that depend on the network. Some forty texts are shorter, so that they fit in *Large*.

What was checked, and what to look at on the Vita: [docs/design/tests-2.0.md](docs/design/tests-2.0.md).

## 2.0.0-rc.3 "Pleine Lune" (2026-12-26)

rc.2 with what a reading of the whole code found: eleven defects corrected, less waiting at a few places, and nothing
else new. Checked on a PC only, like rc.1 and rc.2. **To install in place of them**; the PCs stay paired.

### Corrected

- **Forget this PC** could delete the folder of the next PC of the list, with its pairing, instead of the one shown.
- **Restart the connection**, when the PC did not answer at once: *Try again* went back to the menus. It now tries again.
- After a display chosen in the in-game menu, a pause asked for a new stream that nothing called for. Going between
  *Smooth* and *Lowest latency* during a pause no longer needs one either; *Paced* still does.
- An update could be refused as damaged although its file was right, for some sizes of the files in it.
- A file being saved when the Vita was cut off (settings, a PC's details, sessions, favourites) could be lost. The former
  one now stays until the new one is whole.
- Adding a PC that was already there, then giving up before the end, made VitaMoon believe it was no longer paired.
- A PC given another name, or added by its address, was not recognised when its address at home changed.
- **Corner shortcuts**: a key of the PC could stay held down when the menu or a pause opened with a finger on a corner.
- The display chosen for one game only became the one of every game after a change in the in-game menu.
- A pause asked for at the very moment the connection was lost ended the game's stream instead of connecting again.
- When the Vita refused to open its keyboard, the screen stayed stuck. A message now says so. It also gives up when no
  keyboard has come after three seconds.
- The connection test shown for a PC could be the one of the PC seen before.
- A cover whose download or writing was cut short stayed incomplete; it is downloaded again.

### Improved

- **Playing over the Internet**: VitaMoon waits longer for a PC that is slow to answer (8 seconds to connect instead of 3)
  before it says that the PC does not answer.
- **A game chosen while the list of games is being updated** starts at once: the update gives way, where the screen could
  stay still for several seconds.

What was checked, and what to look at on the Vita: [docs/design/tests-2.0.md](docs/design/tests-2.0.md).

## 2.0.0-rc.2 "Pleine Lune" (2026-12-25)

rc.1 with one change: the pairing with the PC can no longer be lost by trying 2.0. **To install in place of rc.1.** Like
it, checked on a PC only: **nothing of 2.0 has run on a Vita yet**. Keep the `.vpk` file of the version you play with.

- **The pairing key is no longer encrypted** on the memory card. 2.0.0-beta.1 to rc.1 encrypted it at the first
  connection, and versions before 2.0 cannot read it then: going back to one of them meant pairing the PC again, with a
  code to type on it. VitaMoon now reads the key of 1.x and writes nothing. **Going back to 1.7** is installing it over
  2.0: the PCs stay paired.
- **A pairing that is there is never replaced.** When its files could not be read, rc.1 made new ones in their place, and
  the PC asked for a code. A message now says so, and the files stay as they are.
- A key already encrypted by beta.1, beta.2 or rc.1 is read, and put back as it was at the first connection.
- As before 2.0, whoever has the whole `ux0:data/vitamoon` folder can use its key: do not give it to anyone. The report of
  a session does not have it.
- Why, and what was checked: [docs/design/tests-2.0.md](docs/design/tests-2.0.md).

## 2.0.0-rc.1 "Pleine Lune" (2026-12-25)

The version candidate of 2.0: what beta.1 and beta.2 made, and eight things that were missing for an app one can keep.
Checked on a PC, screen by screen in three languages and two sizes of text, and through 46 journeys from the first
launch to the end of a game. **Nothing of 2.0 has run on a Vita yet**: this is the version to try there. The Smooth
display works as before.

### New

- **VitaMoon updates itself**: *Help > About > Look for an update*. It says what the new version brings, downloads it,
  checks it, installs it and opens again. The file must have the sum that GitHub gives, over a connection whose
  certificate is checked. If it is interrupted, it finishes at the next start; the file stays in
  `ux0:data/vitamoon/update` until the new version has started, for VitaShell. *Settings > Advanced > New versions*:
  final versions, betas too, or none; those who use a beta are told of the next ones. This version is installed with
  VitaShell; the next ones can be from the app.
- **Text size** (*Look*): *Large*, the default, or *Normal*, as before. The small texts of the menus and of the in-game
  menu change at once.
- **A game can be hidden**, in its options (△). It stays on the PC and keeps its sessions; it comes back from the
  options of the PC, *Hidden games*.
- **□ lowers the bitrate** of a game after a session that the network spoiled, by about a quarter; the other games keep
  theirs.
- **The report of a session on a phone**: *Sessions*, △, *Report on a phone*. The phone reads a QR code, on the same
  Wi-Fi, and downloads the figures and the log in one file. The addresses and the names of the PCs are taken out of it
  first.
- **The sections fade into each other, and soft sounds** (*Look*: *Transitions*, *Menu sounds*). No sound of the menus
  during a game.

### Quicker

- **The start of a game**: the statistics files are opened once the stream runs, 0.6 s less before the first picture.
  The exchanges that prepare the stream (4.6 s of the 8.4 s of a start, over 65 starts) no longer wait for the PC to
  close each connection; what this saves is not known yet, and the log now times each one.
- **The opening of the app**: 2.7 s until now, about 2 s expected. The icon font held 4365 characters for 14 used; half
  of the characters drawn ahead are now drawn once the games show; the mark goes to its place faster. The package is
  half a megabyte smaller.

### Corrected

- **No waiting for a PC left at home**: when the Vita is on another network than the PC, VitaMoon says at once that it
  does not answer, instead of trying to wake it up for a minute and a quarter.
- The statistics file gave the usual bitrate for a game that has its own.

### Under the bonnet

- Four new tests: the update, against a server that plays GitHub well and badly and with an interruption after each
  file; the report, by real connections; the exchanges that start a stream, against a PC that closes its connections
  late; the sounds.
- The LiveArea page has no version number any more: the Vita would keep the old one after an update from the app. The
  version is in *Help > About*.
- How it works: [updating from the app](docs/design/architecture.md#updating-from-the-app),
  [the report of a session](docs/design/architecture.md#the-report-of-a-session). What was measured, and what to look at
  on the Vita: [docs/design/tests-2.0.md](docs/design/tests-2.0.md).

## 2.0.0-beta.2 "Pleine Lune" (2026-12-25)

The second of the two betas of 2.0: the menus, made again as one whole from mock-ups agreed on first. What
beta.1 changed under them is untouched, and the Smooth display works as before. Checked on a PC, screen by
screen in three languages and through 39 journeys from the first launch to the end of a game; nothing has run
on a Vita yet.

### One structure

- **One screen, five sections**: *Games*, *PC*, *Sessions*, *Settings*, *Help*, in a menu on the left that is
  always there. The home screen, the library, the list of computers and the classic menu, which showed the same
  things in four ways, are gone.
- **The same buttons everywhere**: the arrows only move, ✕ opens, ○ goes back, △ gives the options of what is
  selected, L and R change tab. □ no longer quits a game.
- **Everything by touch too**: a first touch selects, a second one opens; the menu, the tabs, the buttons and
  the hints at the bottom act at once; lists scroll with the finger.
- **One look**: one grid, one white frame around what is selected, one side sheet for choices, one message for
  questions and errors. The colour of the theme means the main action or the value in use, nothing else. No more
  black shadow under the covers. A cover that comes back empty from the PC shows the name of the game instead.
  The large moon of the sky moved to the corner, clear of the texts.

### The way to a game

- **A guided first launch**: find the PC, pair with it, test the connection. The address can carry a port.
- **The connection test**: thirty round trips in about two seconds, how regular they are, the Wi-Fi signal, and
  what it means; a lower bitrate is offered when the connection is short. Also in the options of a PC, for the
  home and the Internet address.
- **The games are there before the PC answers**, as they were last seen, and stay when it is off.
- **A start in four steps**, each one shown, which ○ cancels at any time. If the PC is asleep, VitaMoon wakes it
  up and waits for it, a minute and a quarter at most.
- **Errors that say what to do**, with a button for it: try again, *I am away*, *I am at home*, pair again.
- **Settings for one game**: its display and its bitrate, in its options (△).

### During a game

- **The in-game menu** is made like the others, works by touch, and also opens with **three fingers** put on the
  screen together. What serves to play comes first, the measuring tools apart, then the pause and the exit.
- **Statistics on screen**: off, light (pictures a second, delay, bitrate) or full (the network, the decoder, the
  losses as well).
- **A finger keeps the zone it was put down on** until it is lifted, on the rear pad and in the corners: a finger
  that slides no longer changes button (an idea of VitaRPS5, by Mauricio).

### Sessions

- **Every time played, with a rating**: *Good*, *Average* or *Poor*, the cuts along a line, the figures, and one
  sentence on what to try. The rating counts what is seen: stops of 0.3 seconds or more, how long they lasted, how
  many of the pictures expected were shown. The last sessions of 1.x are taken over, without their cuts.

### Settings

Five tabs, each value chosen in a list that says what it does, with *Recommended* on the one the tests chose.
Half of the 1.7 settings are gone or put away:

| Where | What |
|---|---|
| **In Advanced now** | low-latency sound, sound on the PC too, wait for late packets, size of the packets, pictures at once, quick repair, full speed, adapt the PC's screen, swap L1 R1 and L2 R2, button file, PS button to the PC, double tap to sprint, tap to click, pointer acceleration, edges of the rear pad, keep the Vita awake, detailed log |
| **Gone, always at the value the tests chose** | decoder catch-up, fast colour decoding, spread the work over the cores, controls in step with the Vita, match the screen's rate, keep the link to the PC open, smooth edges, optimise for the Internet |
| **Replaced** | the performance profile, by the display alone; the figures in the library, by the Sessions; the delay of the double tap, now chosen with it |
| **Gone, it did nothing** | the two sensitivities of the motion sensors: no code had read them since the first version. The games set their own |
| **New** | statistics light or full; new versions (*Advanced*): VitaMoon says when a new final version is out. GitHub is asked for its number once a day, nothing is sent |

A settings file of 1.x is read as it is; what no longer exists is ignored.

### Under the bonnet

- 12 files of old screens replaced by a kit of parts and one file for each section; the rules are written in
  [docs/design/architecture.md](docs/design/architecture.md#the-interface).
- 527 texts in English, French and Spanish, written again for the most part, checked for their length on every
  screen.
- Five new tests on a PC (games, sessions, connection test, version numbers, touch zones), the one of the in-game
  menu extended to fingers. 39 journeys replayed through the real menus, also with memory checks.
- **Guides written again** for 2.0, in [English](docs/GUIDE.md) and [French](docs/GUIDE-FR.md), and one to
  [measure and report](docs/MESURER.md) in French.

## 2.0.0-beta.1 "Pleine Lune" (2026-12-25)

The first of the two betas of 2.0: everything under the menus. The menus themselves, redone as one whole,
come with beta.2, so that a change felt in a game can be traced to one of the two. Built on what
1.7.0-rc.1 settled; there is no final 1.7. The Smooth display works as before. Nothing below has run on a
Vita yet.

### In a game

- **Lighter frames.** The menus are drawn with four samples per pixel to smooth their edges, and so was
  the game's picture, which has no edge to smooth: about 4.7 ms to draw a frame until now. The game is now
  drawn without it, the quick menu still with it. The Smooth display already waits as long as the drawing
  allows, so it follows by itself. The log says whether the Vita took it (`edge smoothing (4x): menus
  only`); how much it gives is to be read in the next session's `render` figures.
- **Keep going after a loss** (*Settings > Performance*, off). When a frame is lost, the PC must send a full
  picture before the Vita can go on, and the image stops until then. With this option it goes on, damaged
  for a moment. If the decoder refuses a damaged frame, the picture stops as before.
- **A lost full picture is asked for again after half a second.** Until now it took 120 lost frames, two
  seconds at 60 a second: seen twice in the logs of December.
- **Quick menu.** First what serves to play: the display, the statistics, the keyboard, the pause; the three
  measuring tools are behind one row. New: **Restart the connection**, which ends the stream and starts it
  again on the same game, for a stream that has gone wrong without being lost.
- **Fix**: START + left, which opens the keyboard, reached the game for an instant when the keyboard closed.

### Around it

- **Waking the PC**: the signal is sent again every second for 30 seconds, to the PC's network and to the
  Vita's own; one signal can be lost, and some network cards miss the first (an idea of chiaki-ng).
- **The pairing key is encrypted** on the memory card, with a passphrase made from the console: a card or a
  backup read elsewhere no longer gives control of the PC. The PCs already paired stay paired. **Going back
  to an older version** then means forgetting the PC and pairing it again, since that version cannot read
  the key.
- **The pairing is stricter**: lengths and random numbers are checked. A small leak at each pairing is gone.
- **Hundreds of games**: opening the menu of a PC with more than about two hundred games closed the app
  (the list was built on the stack). The library and its covers go up to 512 games instead of 128.

### Under the bonnet

- moonlight-common-c takes 20 fixes chosen among the 109 changes made upstream since our copy: a controller
  packet used after being freed, two threads changing the frame being received, memory lost at each start,
  a stream that a stranger's packet could end... The list and what was left aside are in
  [third_party/patches/README.md](third_party/patches/README.md).
- The original display of vita-moonlight and its frame pacer, out of reach since 1.6.0-beta.4, are gone. If
  the display thread cannot start, the stream says so instead of falling back on them.
- The longest functions (pairing, decoding, network search, statistics, controls) are cut into named steps.
  The build gives no warning any more (22 before).
- Each version keeps its symbols (`vitamoon-v<version>.elf.xz`) next to its VPK: a crash file can be read
  long after.
- Tests on a PC: `test_loss.c` (what follows a lost frame, on the library's real file), `test_identity.c`
  (the key), `test_pair.c` (the whole pairing against the PC's side of it), `test_quickmenu.c` rewritten, the
  wake-up packet, the translations checked against the sources; one more journey (`j_quickmenu_restart`).

### The project

- **The whole journey is traceable**: [docs/HISTORY.md](docs/HISTORY.md) and
  [docs/HISTORIQUE.md](docs/HISTORIQUE.md) tell every version since the first, what its tests showed and what
  that led to. Each version, betas included, has its page under Releases again, with its files. The notes of
  the eleven betas of 1.0.0 are in this changelog. The tests refuse a version without its history.

## 1.7.0-rc.1 "Premier Quartier" (2026-12-22)

The version candidate of 1.7.0: what the tests of 1.7.0-beta.4 settled (15 to 21 December 2026, Final
Fantasy IX at 60 frames a second, 960 x 544, about 9 hours of play), the fixes they called for, and no
test option left. Details: [docs/design/tests-1.7.md](docs/design/tests-1.7.md).

- **On-screen keyboard fixed** (quick menu > *Keyboard*, START + left): with the *Text* layout, the
  default since 1.0.0-beta.2, the Vita refused to open it (0x80100703, "invalid parameter", log of 22
  December 2026, eight tries on the Windows sign-in screen): no language was given to the keyboard. It now
  gets the language of the menus, not forced (the Vita's own keyboards stay offered), as SDL does; if the
  Vita still refuses, VitaMoon tries once more with the English keyboard of the fork this keyboard comes
  from (AorsiniYT/vita-moonlight-motion), and logs both answers. Typed text still reaches the PC as text,
  whatever its keyboard layout. The buffer for the typed text gets the room the Vita's keyboard may use
  (SDL's size), and its work area is word-aligned.
- **Spaced decoder calls and two-step decoder always on**, their rows gone from *Advanced*: 41 ms on the
  Vita side instead of 68 in Smooth (T12), one picture less inside the decoder (T9), as smooth. They follow
  the display (`config_decoder_tuned()`): on with Smooth and Lowest latency, off with Paced, never
  measured with them, as the Paced profile set them. Their keys in the settings file are no longer read
  nor written. The Paced profile's help says so.
- **Removed: Adaptive Smooth** (test T13 of beta.4) and its row in the quick menu: no effect measured
  over 2 h 40 of play with it and 1 h 20 without (refreshes without a new frame in the seconds with a
  late frame: 4.9 a second with it, 5.2 without; 42 ms on the Vita side against 41). The CSV loses its
  `adapt_on` column; `late_arr` stays.
- **No more *Tests (beta)***: the category held only that test. The home screen's Settings preview shows
  six cards, Touch and Advanced over two columns each. The quick menu has nine rows.
- **Launching a game from the home screen**: one request less. The PC's status was read three times in a
  second (two `/serverinfo` to open it, a third one by the library); it is not read again when it is
  under 3 s old, about 0.3 s less of a still moon. While the PC's games are read, the moon says so
  (*Reading the games of the PC...*).
- **One .txt per stream to send**: the statistics `.txt` (`stats/session-<date>.txt`) now ends with the
  log of the stream, from its launch to its end (or to the pause, replaced at the next summary like the
  summary itself): the settings, the summary and what happened in one file. The `.csv` still has the
  figures of every second, and `logs/` the log of the whole run.
- **Controls**: how often they are really read, for the delay of the controls. The summary gives the
  interval between two controller reads (p50, p95, p99, max) and the log a line at the end of the stream
  (`controls read every ... ms`). The in-game delay meter starts at the reading: the wait before it, half
  an interval on average, is not in it.
- **Not changed**: the sound queue of moonlight-common-c (30 packets). Its 31 overflows in the logs of
  15 to 21 December all came right after a Wi-Fi freeze, when the sound that waited arrives at once; the
  low-latency sound drops sound piled up after a freeze anyway, so a larger queue would delay the sound,
  not save it. The connection warning is the one of 1.7.0-beta.2 (Pill, Line).
- Tests: `test_config.c` (the decoder's tuning by display, the old keys read without harm and not written
  again); `test_adaptive.c` keeps the late frames only; `test_quickmenu.c` (nine rows). The UI preview goes
  through six categories.

## 1.7.0-beta.4 "Premier Quartier" (2026-12-13)

What the tests of 1.7.0-beta.3 settled (13 December 2026, Final Fantasy IX at 60 frames a second, 960 x
544, at home), one new test for the smoothness the two-step decoder may cost on an irregular Wi-Fi, and
two small fixes. Details: [docs/design/tests-1.7.md](docs/design/tests-1.7.md).

- **Two-step decoder** moves to *Advanced*, on by default: 41 ms on the Vita side instead of 68 in Smooth,
  28 instead of 56 in Lowest latency, 0.5 % of the pictures lost, as smooth on calm seconds (58.0 new frames
  a second, between the two rounds without it, 58.3 and 55.5). The Smooth and Lowest latency profiles turn
  it on, Paced leaves it off (not measured with that display). A settings file without the new key takes
  the default of its display; the beta's test key is no longer read. Its settings stay in the decoder
  until VitaMoon is restarted: after turning it off, restart VitaMoon (the help says so, the log warns).
- **Two-step decoder, on a firmware without Sony's internal calls**: VitaMoon still starts and uses the
  usual decoder. The decoder's and the codec engine's stub libraries are linked weak; each internal call
  is checked before the first one is made (the log names a missing one), and a refused setting of the
  decoder (config 2, decode mode 0x80) now means the usual decoder instead of going on.
- **New in Tests (beta)**, off by default: **Adaptive Smooth**. Without the two-step decoder, the decoder
  kept about 2 frames of its own, which also absorbed late frames. With the test, the Smooth display keeps
  the reserve frame a late frame leaves behind it, for 10 s after the last frame that came 35 ms or more
  late (compared with the time between their captures on the PC, so a frame the game skipped is not late),
  instead of dropping it after a third of a second: about 17 ms more delay while it is kept. The quick menu
  switches it at once (*Adaptive Smooth (test)*, a marker goes in the statistics). New CSV columns in place
  of the stronger catch-up's: `adapt_on` (refreshes with the reserve kept) and `late_arr` (late frames);
  the summary gives both.
- **Removed**: *Stronger catch-up* (T5; no measurable gain, and the two-step decoder reads its pictures
  itself).
- **Settings**: a test turned on shows "Recommended: Off" next to its help.
- **Statistics**: one summary at the end of the `.txt` when the game is quit from the pause (the
  summary written at the pause is replaced by the whole session's, instead of both).
- **Quick menu**: ten rows, a little closer together, so that it stays on the screen.
- Tests: `test_adaptive.c` (late frames, when the reserve is kept, a model of the Smooth display: a frame
  40 ms late repeats one picture instead of two); `test_config.c` (the new setting, its default by
  display, the removed tests ignored); `test_quickmenu.c` (the new row).

## 1.7.0-beta.3 "Premier Quartier" (2026-12-13)

What the tests of the two-step decoder showed (12 and 13 December 2026, Final Fantasy IX at 60 frames a
second, firmware 3.65, two frame traces of 5 minutes) and the fixes they called for. Details:
[docs/design/tests-1.7.md](docs/design/tests-1.7.md).

- **Two-step decoder** (*Tests (beta)*, off by default): about 36 ms less on the Vita side in Smooth (37
  ms instead of 71 to 76), but one picture in ten was overwritten before being seen. The trace showed
  why: the reads stopped as soon as the next frame waited, about 1 ms before the picture left the
  decoder. Now they go on until this frame's picture is out (13 ms at most), unless 3 frames wait, and
  they come every 0.5 ms instead of about 1.9; the log gives the real interval.
- **Two-step decoder, after a Wi-Fi freeze**: the decoder is never more than 3 frames ahead; the frames
  that arrived together wait in the frame queue instead.
- **Removed**: the probe of the decoder's "work picture" (nothing came out, twice).
- **Statistics**: the session summary is also written when the stream is paused, so closing VitaMoon
  from the library while paused no longer loses it.
- **Home screen**: the covers stay loaded while Settings or Help is open, instead of being read again
  (a hitch of about 25 ms per cover) at each return.

## 1.7.0-beta.2 "Premier Quartier" (2026-12-12)

What the tests of 1.7.0-beta.1 settled (11 and 12 December 2026, Final Fantasy IX at 60 frames a second,
960 x 544, at home), one new test aimed at the two frames the decoder still keeps, and the fixes the
sessions showed. Details: [docs/design/tests-1.7.md](docs/design/tests-1.7.md).

- **Spaced decoder calls** move to *Advanced*, on by default: the decoder kept 2.1 pictures instead of
  3.2, 17 to 20 ms less on the Vita side, in Smooth and in Lowest latency, as smooth and for the same
  battery (T9). The Smooth and Lowest latency profiles turn it on, Paced leaves it off (not measured
  with that display; it can be turned on by hand). A settings file without the new key takes the
  default of its display.
- **Removed**: *Frames without timestamps* (T8: no effect) and *Stream in 848 x 480* (T10: no gain, a
  softer picture), with their code.
- **New in Tests (beta)**, off by default: **Two-step decoder** (T12). The decoder is set up through the
  firmware's internal calls, as OpenNOW-vita, VitaIPTV and FFmpeg-vita do; each frame is fed by one call
  and a ready picture read by another, asked again every 1 ms until the next frame, so that a picture
  finished between two arrivals leaves at once. Any refused step falls back to the usual decoder,
  logged. For the first 10 s a probe also asks for the decoder's "work picture" (log only).
- **Profiles**: *At home* is called **Smooth** again (*Fluide*, *Fluido*); *At home* only names the
  connection.
- **Home screen**: covers are read in one go instead of 256 reads each, which removes the hitch (eight
  frames of about 0.1 s) when the home comes back after a stream; the log gives their loading time. The
  `menu: home` line no longer counts a stream started from the home.
- **Logs**: the box's Internet address is cut (`203.0.x.x`; a name keeps its last two labels), so that
  a log can be shared.
- **Settings help**: every description rewritten, in English, French and Spanish.
- Tests: `test_config.c` (the new setting, its default by display, the removed tests ignored);
  `test_route.c` (the address in the logs).

## 1.7.0-beta.1 "Premier Quartier" (2026-12-11)

What the three weeks of tests of 1.6 decided (23 November to 11 December 2026, Final Fantasy IX at 60
frames a second, at home and over the Internet), three options aimed at the frames the decoder keeps,
and the menus. Details: [docs/design/tests-1.7.md](docs/design/tests-1.7.md).

- **Kept from the tests**: the *Smooth* profile is renamed **At home** (*Maison*, *En casa*) and stays
  the default (one frame more than Low latency, 57 new frames a second against 46 to 51; rated 4/5
  against 3.5/5). The **queue of 60 frames** before the decoder is always on (test T6: it absorbed the
  aftershocks of Wi-Fi freezes without an overflow). *Show frames at once* moves to *Advanced*, off
  (about 9 ms sooner, frames torn in two). *Stronger catch-up* stays in *Tests (beta)*.
- **Removed**: *Skip late frames* (with the queue of 60, the delay is back to normal within a second of a
  freeze); its code, `late_frames.h` and its PC test. The CSV keeps its `late_hidden` column (0).
- **New in Tests (beta)**, off by default, to try A-B-A:
  - **Frames without timestamps**: the access units reach the decoder with an empty pts, as FFmpeg's
    h264_vita sends them in low-delay mode, which Vita Moonlight says keeps one frame less. The frame of
    each picture is then taken from the feeding order, so the trace and the delay meter still work;
    with timestamps that order is checked against them at every picture (log `picture order`).
  - **Spaced decoder calls**: at least 10 ms between two frames fed to the decoder unless 3 wait (at
    most 10 ms of wait). In the traces of December, a call less than 8 ms after the previous one gave
    no picture 7 to 10 % of the time (0 to 1 % from 9 ms), and each such call leaves one picture more
    inside. Every stream now logs its close calls and their empty answers (`decoder calls`).
  - **Stream in 848 x 480**: the PC is asked for 848 x 480 at the same bitrate, decoded at that size
    and stretched to the screen by the GPU.
- **Settings open at once**: they no longer stop the PC scan first (up to 2 s of frozen screen). The scan
  stops within about 100 ms anywhere else (non-blocking connections, name lookups aborted) and logs how
  long it took. Each menu page logs its first frame, frame rate and worst frame (`menu:`). Texts known
  to fit are not measured again at every frame; the Settings help is cut into lines only when it
  changes.
- **Settings help**: for 15 settings the help line describes the value chosen, with the cost measured in
  the tests and when to use it; **Recommended** on its right for the values the tests retained
  (Performance follows the profile in use), the line in orange for the values found worse. English,
  French and Spanish; the UI preview checks that each fits its two lines (`settings_help`).
- **Quick menu > Display**: Smooth or Low latency, switched during the stream (a marker goes in the
  statistics) and kept for the next ones. In Smooth, the quick menu no longer drops the display to 30
  frames a second nor raises its margin for the minutes after; the statistics line is not drawn under it.
- **Connection warning** (*General > Connection warning*: Pill, Line, No warning) instead of the blinking
  icon in the bottom left corner: the cause in words at the top for 3 s, then a small sign in the
  corner, kept 3 s after the end; orange for a poor connection, red when no picture came for 0.5 s (the
  frozen picture is drawn again with the warning).
- **In-game delay meter**: an answer more than 200 ms after its press on a still screen (reference under
  2 KB) is counted as doubtful, not measured (the 5 such answers of the 1.6 sessions, 224 to 313 ms,
  were other movements).
- **Build**: room kept after the code for vita-elf-create's module data (`__sce_headroom`): the build
  failed with "segment 1 overlaps" once the code reached a certain size.
- Tests: `test_netind.c` 17 checks (the connection warning); `test_press.c` 34 (doubtful answers);
  `test_config.c` (new settings, removed ones ignored); `test_quickmenu.c` (the Display row). Preview:
  `net_warning` and `settings_help`; the quick menu has nine rows.

## 1.6.0-beta.4 "Premier Croissant" (2026-12-06)

What the week of tests of 1.6.0-beta.3 settled (23 November to 5 December 2026, Final Fantasy IX at 60
frames a second, at home and over the Internet), two options to try, and the measurements that were
missing to explain the rest.

- **Defaults**: *Maximum CPU and GPU speed* is off. At 444 / 222 MHz the Vita decoded and drew faster
  (4.3 → 3.8 ms, 4.8 → 3.0 ms) but the delay fell by 5 ms only, less than between two identical
  sessions, for 17.5 % of battery an hour against 16.4 %. A setting already saved is kept.
- **Removed**:
  - the *Original* profile and the *Direct* display (with its *Frame pacer* and *Wait for the screen
    refresh* rows): a little worse than *Lowest latency* in the tests (about 12 ms more on the Vita
    side on the test page, 4 to 9 ms more in game, more frames lost). A saved Direct display becomes
    Low latency; the Direct path stays only as the fallback if the display thread cannot start;
  - from *Tests (beta)*: the decoder's delay mode (Low equalled Off at 960 x 544; Mode 1, Mode 2 and
    High refused with 0x80620002; meant for B-frames, which Sunshine does not send), the decoder's
    reference frames (now always 4; 1 at 1280 x 720 left as many pictures in the decoder), and the 5 ms
    sound packets (the sound queue then held 150 ms instead of 300 and overflowed at each Wi-Fi freeze
    of 0.15 s or more). The build no longer makes the decoder's import stub (`cmake/vita/`).
  - Kept in *Tests (beta)*: *Show frames at once* (about 9 ms less, but tearing) and *Skip late frames*.
- **New in Tests (beta)**, off by default:
  - **Stronger catch-up**: the decoder catch-up probes every frame above the level of the stream's
    first empty answer (logged), and asks again up to 4 times, 1.5 ms apart, while no frame waits to be
    decoded. In game the decoder still kept 3 pictures where the test page kept 2; this tries to get
    the third out before the next frame arrives. Needs *Decoder catch-up*.
  - **Longer frame queue**: 60 complete frames may wait for the decoder instead of 15, so that the
    frames held back by a Wi-Fi freeze, arriving together, are not all thrown away by an overflow
    (which then waits for a key frame). moonlight-common-c patch 0005 (`LiVitaDecodeQueueSize()`); its
    overflow log line now gives the frame number.
- **Quick menu > Trace every frame for 5 min**: one line per frame in `stats/session-<date>-trace.csv`,
  from the PC's capture and its capture + encode time to the first packet, the whole frame, the
  decoder call, the picture leaving the decoder (pictures still inside, which call gave it), the
  display taking it, the flip and the refresh that shows it; replaced, never seen, hidden as late. The
  same row shows the time left and ends it sooner. Written 3 s behind the stream, about 8 KB a second (2.3 MB in all)
  (`src/video/frame_trace.c`, `frame_trace_logic.h`).
- **New per-second columns**, for every display: refreshes with a new frame (`new_vis`), without
  (`no_new`), frames flipped but never seen because a later flip landed on the same refresh
  (`superseded`), flip to that refresh (`slack_p10_us`, `slack_p50_us`), Wi-Fi in dBm as the Vita gives
  it (`wifi_dbm`), the longest stall of the second (`stall_ms`), the stronger catch-up's tries
  (`pull_retry`, `pull_retry_got`) and whether a trace runs (`trace`). The `.txt` summary adds new
  frames on screen a second, flip to refresh, and the stalls.
- **Stalls**: no frame for 100 ms or more writes a `stall` log line when the next one arrives (how long,
  frames lost, frames waiting behind it, ping).
- **In-game delay meter**: each press also gets the ping, the answering frame's capture + encode time,
  and what the PC took to react (`pc_react_us` = first packet − press sent − ping − capture and
  encoding: the game and the wait for its next capture). An answer must start within 0.4 s of the
  press (1 s before: in the beta.3 sessions, answers matched over 0.5 s late were other movements;
  the right ones reached their first packet 65 to 119 ms after the press). The CSV, the minute's log
  line and the summary count only the reliable presses (in order, unambiguous, made on a still
  screen), marked `reliable` in the presses file.
- **Fix**: with *Maximum CPU and GPU speed* turned off without restarting VitaMoon, the GPU stayed at
  222 MHz for the next stream (the CPU was back at 333). Putting the clocks back now sets the GPU again
  after its crossbar, reads them back and logs any that differ; a stream with the setting off puts the
  GPU back if it finds it high. The likely cause (the GPU at 111 MHz refused while its crossbar was
  still at 166) is not confirmed on a Vita: the log will say.
- Tests: `test_trace.c` 30 checks (the trace against a simulated stream); `test_press.c` 32 (the 0.4 s
  limit, reliable presses, the PC's reaction); `test_config.c` (defaults, a saved Direct display,
  removed settings ignored); `test_misc.c` (trace files pruned with their stream); `test_quickmenu.c`
  (the new row). The quick menu screenshot shows its eight rows.

## 1.6.0-beta.3 "Premier Croissant" (2026-11-28)

Measurements only, for a week of tests: nothing changes in the stream itself. Each stream's files say
more about where a delay or a stutter comes from, and the in-game delay is measured without the test
page.

- **In-game delay meter** (the idea of VitaRPS5's `PIPE/PRESS`, written again: `src/video/press_logic.h`,
  `press_meter.c`). On a still screen such as a game menu, the PC's answer to a button press is the first
  frame much larger than the ones before it (three times the second largest of the last eight calm
  frames, and 1.5 KB more); it is matched to the oldest press waiting. Each measured press goes to
  `stats/session-<date>-presses.csv`: from the controller read to the answer's first packet (the PC's
  whole part: network both ways, the game, capture, encoding), the frame complete, decoded, on screen;
  the answer's size against the quiet reference, how many presses could have caused it, presses made
  while the screen was still moving. The `.txt` gets the percentiles of the unambiguous ones and the
  counts of presses with no answer and answers with no press. Best at one or two presses a second; the
  quick menu's delay test keeps its own measure and the meter ignores its presses.
- **Quick menu > Mark this moment (statistics)**: numbers the second in the CSV (`mark`) and logs when
  the menu was opened, to find a moment felt during play.
- **New columns** at the end of the per-second CSV (the legend is in the `.txt`):
  - network: video packets received, holes in their sequence and those filled late (lost packets, not
    only lost frames; moonlight-common-c patch 0004), frame sizes, the speed at which the packets of a
    frame of 4 KB or more arrive (the Wi-Fi's real pace);
  - cadence: the longest gap between the PC's capture times of two frames in a row and those over 1.5
    frame times (a game or a Sunshine that skipped), and how much the network changed the gaps
    between arrivals;
  - the median and 95th percentile of first packet to screen for each second; the smallest capture +
    encode time on the PC;
  - controls: controller states sent, read to hand-off, hand-off to the network
    (`LiVitaInputSent()`, patch 0004), the longest gap between two controller reads;
  - presses sent and measured, and their average press to screen;
  - for nine threads (video and sound reception and decoding, display, low-latency sound output,
    controls, their sending, control stream): the time each ran during the second and how often it
    was interrupted or pushed aside (`src/video/thread_stats.c`);
  - the Vita's clock, to line the file up with Sunshine's log or PresentMon on the PC.
- The log's line of each minute adds the packets lost and the presses measured.
- The statistics of the last **100** streams and the logs of the last **100** runs are kept (30 before).
  A CSV now takes about 2 MB an hour.
- Left out: the data waiting in the network socket, which VitaRPS5 reads through an undocumented call
  (`sceNetGetSockInfo()`) it had to check at start; the threads' run time covers the reception side.
- Tests: `test_press.c` 23 checks (the detector against simulated streams); `test_misc.c` and
  `test_log.c` keep 100 streams and 100 runs, presses files with their stream; `test_quickmenu.c` the
  new row.

## 1.6.0-beta.2 "Premier Croissant" (2026-11-22)

Fixes the detection of where the Vita is, found on a Vita with beta.1: at home on the Away
connection, the PC showed *Online (away)* instead of *On the home network*.

- Cause: the network search asks "which GameStream PCs are here?" (mDNS) only when its socket opens,
  at the start of each scan, and the PCs answer each question once. The status is checked again
  every few seconds, so only the first pass could hear the PC; the next ones went to the Internet
  address, which the box sends back inside (NAT loopback). The PC previews simulated an answer on
  every pass, which hid it.
- The question is now asked again for each PC on each pass (`udp_sniffer_vita_query`, a 38-byte
  question on the local network). The *Address changed* detection at home benefits too: it could also
  only see a change on the first pass.
- Away, a PC that answers at its home address (a private one: 192.168.x.x and the like) also means
  the Vita is at home. Away from home, that try fails within 1 s.
- The other way round, new: at home on the Home connection, a PC silent at home but answering at its
  Internet address means the Vita is away. It shows *Reachable away*; the large card offers *Switch to
  Away*, and X on the PC asks before switching and connecting.
- Away with no Internet address but heard at home: *On the home network* first (switching back is
  what helps).
- No answer at home: the question offering the Away connection only comes when an Internet address
  is known; otherwise the plain message, as before.
- The box's public address (STUN) is asked in a thread of its own: a slow name server can no longer
  hold the scan (the menus wait for the scan to stop). The Internet address of a PC just added comes
  from it, once the PC answers at home, instead of being asked during the pairing.
- Names are looked up with the system's own timeout and retries (0, 0), as vitasdk's `gethostbyname()`
  and `getaddrinfo()` do: their units are not documented. A name is looked up once per scan, and
  again when the PC stops answering, 30 s apart at most.
- An address typed with spaces or a `:port` after it (the form the menus show) is cleaned.
- The large card keeps one line of advice: shorter sentences for *No Internet address*,
  *Unreachable* and *Reachable away* (the Computers page keeps the full ones).
- When a scan starts, what the previous one found is forgotten first, even if the previous one is
  still ending: a switch between Home and Away no longer shows the other connection's states for a
  moment.
- Tests: `test_route.c` 49 checks (the new state, the order of states, addresses as typed); journeys
  `j_pc_does_not_answer` (no Internet address: plain message), `j_pc_does_not_answer_offer_away`,
  `j_pc_does_not_answer_switch_away` (tried at once at the Internet address); preview scenarios
  `home_away_only`, `home_away_only_pcs`, `away_hero_no_address`, `away_hero_unreachable`. Still not
  testable on a PC: the network search, the name lookup and STUN on a Vita.

## 1.6.0-beta.1 "Premier Croissant" (2026-11-22)

Playing away from home: a *Connection* setting, Home or Away, picks which address of the PC is used,
each with its own bitrate. Settings and pairings are kept; at home nothing changes unless Away is
chosen.

- *Settings > General > Connection*: **At home** (the default) uses only the PC's address on the home
  network: the Internet address is no longer tried after it. **Away** uses only its Internet address
  (the box's public IP, or a name such as a DynDNS one), with the Away bitrate.
- A saved PC keeps its two addresses apart. Up to 1.5, *Change the address* and the "new address"
  question wrote the same address in both, which lost the Internet address; and a `prefer_external`
  flag chose the order of the tries (no longer read). Now a new home address (found by the scan or
  typed) never touches the Internet address, and the reverse; in Away, the PC's menu offers *Change
  the Internet address* (empty forgets it).
- The Internet address fills itself: when a PC is added from home, and while the scan sees a PC at its
  home address, the box's public IP is asked to a STUN server (Moonlight's own,
  `stun.moonlight-stream.org`, as moonlight-qt does, then `stun.stunprotocol.org`), at most every 10
  minutes. A name typed by hand is never replaced; an old copy of the home address is.
- Names are looked up with the Vita's own resolver (`sceNetResolverStartNtoa`, `src/net_address.c`):
  libcurl, moonlight-common-c and the STUN request only ever get IPs. VitaRPS5 found the usual lookup
  unreliable on the Vita.
- Away, the scan tries each PC at its Internet address (one TCP connection to port 47989 per round,
  a few hundred bytes) and still listens for it on the Vita's network. States: *Online (away)*,
  *Unreachable*, *No Internet address*, *On the home network*. Wake-on-LAN is not offered: it does not
  cross the Internet.
- Reminders: at home, when the PC does not answer, the question offers the Away connection. Away,
  when the PC is heard on the Vita's network, X (or *Switch to At home* on the home screen) offers to go
  back to Home, and takes the address it was heard at as its home address if it changed.
- The *Bitrate* row sets the bitrate of the connection in use (*Away bitrate* in Away). Away's Auto is
  three quarters of Home's: 6 Mbps at 960 x 544, 60 fps. A stream keeps the bitrate it started with:
  Sunshine does not lower it on its own.
- *Optimise for the Internet* (Advanced) says what it does with Sunshine: it only removes the priority
  marks of the video and sound packets. Sunshine computes the video bitrate from the bitrate chosen,
  so the 500 kbps moonlight-common-c takes off for the Internet do not apply. Off by default, at home and
  away.
- Computers page and home preview: the details show the address of the connection in use and the
  connection, instead of the pairing (only paired PCs are listed).
- A bitrate typed by hand goes up to 50 Mbps, what the settings file keeps: a higher one was reset to
  Auto at the next start.
- French: *Réveil du PC* instead of *Réveil à distance* for Wake-on-LAN, not to be read as the Away
  connection.
- The logs and the session statistics say which connection and bitrate a stream used, and at which
  address the PC was opened.
- Tests: `tools/tests/test_route.c` (36 checks), `test_config.c` (the connection and both bitrates);
  preview scenarios `away`, `away_pcs`, `away_at_home`, `away_at_home_pcs`, `away_settings`,
  `home_no_answer`; journeys `j_away_play` (opened at the Internet address, 6000 kbps),
  `j_away_name`, `j_away_no_answer`, `j_pc_does_not_answer_switch_away`. Not tested on a Vita yet:
  the name lookup and the STUN request.

## 1.5.0 "Premier Croissant" (2026-11-22)

The first final version since 1.0.0: everything of the four 1.1.0 betas (in short at the end of this
section), and rounded covers with a selection frame that shows on any cover. It follows 1.1.0-beta.4 directly: there is no final 1.1 to
1.4. Settings and pairings are kept; the stream behaves as in 1.0.0 unless an option of *Tests (beta)*
is turned on.

### New since 1.1.0-beta.4

- Covers have rounded corners, like the coloured tiles shown until they are downloaded: a twelfth of
  their width (10 px for a 120 px cover), so the selected cover, drawn larger, keeps the same shape.
  The corners are made transparent once, when a cover is loaded (`src/gui/cover_shape.c`): drawing
  costs nothing more, it looks right over the moving sky, and covers already downloaded are rounded
  too. Tiles and shadows take the same radius.
- The selected cover, on the home screen as in the library, still grows and now has a 3 px white
  frame, set off from it by a 2 px dark line, so that it shows on a light cover as on a dark one (it
  was a thin gold line on the home and a thin white line in the library, lost on light covers). The
  home keeps its halo in the theme's colour.
- Tests: `tools/tests/test_cover.c` (12 checks: transparent corners, a smooth edge, the four corners
  alike, nothing else touched); `PREVIEW_COVERS=1` gives games of the preview abstract covers (two
  light, two dark, one bright), rendered by `tools/ui-preview/run.sh` in `covers/`.

### Since 1.0.0, in short

- Home screen: a side menu (Home, Library, Computers, Settings, Help, Quit) with a preview of each
  entry; a large card that says what X does (continue the last game, resume a paused stream, wake the
  PC...) and a row of covers (games played last, favourites, *See all*); one element selected at a
  time, clearly shown; the right arrow enters a preview.
- Help page: shortcuts during a stream, touch, adding games in Sunshine, Wi-Fi.
- Bigger covers: 120 x 160 on the home, 140 x 187 in the library (168 x 224 selected).
- Look: Eclipse and the moving sky at a first start (settings already saved are kept).
- Statistics overlay on one line: frames shown per second, receive to screen, bitrate.
- Quick menu: the stream's duration, the battery time left, and a press-to-picture test.
- *Settings > Touch*: the rear touch pad can be turned off.
- *Settings > Tests (beta)*: five options to measure (decoder delay mode, decoder reference frames,
  skip late frames, show frames at once, 5 ms sound packets), all off by default; they stay until
  sessions with them decide what to keep ([docs/design/tests-1.1.md](docs/design/tests-1.1.md)).
- The decoder's memory is freed whatever step of its creation failed.

## 1.1.0-beta.4 "Premier Croissant" (2026-11-19)

Bigger covers, after a test on a Vita: at 96 x 128 they could not be read well. Nothing else changes.

- Home: the row under the large card shows four games and *See all* at 120 x 160 (was five at
  96 x 128): up to two other games played last, then the favourites (so that they stay in sight),
  then the other recent games and the library. The large card is 160 px high (was 182), its cover
  96 x 128 (was 108 x 144).
- Home, Library preview: two rows of five covers at 120 x 160 (was six at 100 x 133), the first
  ten games.
- Library page: covers of 140 x 187 (was 120 x 160), 168 x 224 for the selected one (was 150 x 200);
  about five and a half in sight; the "1 / 8" counter moves up with them.
- Tests: the row's order checked again (`test_home.c`, 60 checks); every screen rendered in three
  languages, the 33 journeys, and the home and library screens clean under AddressSanitizer and UBSan;
  a frame of the home uses at most 7.7% of vita2d's vertex pool, the library 5.8%.

## 1.1.0-beta.3 "Premier Croissant" (2026-11-18)

The home screen reworked after the first tests on a Vita, a Help page, and Eclipse as the starting
look. The *Tests (beta)* options of beta.1 are unchanged.

### Home screen

- One element at a time is selected, and it shows: lifted a little, lit, with a thick border and a
  halo in the theme's colour. A card's button takes the theme's colour only when the card is selected
  (the large card's button was always in that colour, so one could not tell it was selected).
- The same moves everywhere: the right arrow enters the preview of any entry that has something to
  pick (Home, Library, Computers, Settings, Help), the arrows move in it, X acts on what is selected,
  left from the first column or O goes back to the menu. X on a menu entry still opens its page.
- Home: a large card that says what X does now (*Continue* the game played last, *Resume* a paused
  stream, *Wake the PC* when the scan finds it off and its network address is known, *PC options*
  when it does not answer or answers from a new address, *Open the library* before the library has
  been opened once), and under it a row of covers: up to three other games played last, then the
  favourites, then the library's next ones, and *See all*. X on a cover starts the game at once. The
  PC and last-session tiles are gone (the PC's state is on the large card when it matters; the last
  session's figures stay in the library and in the statistics files).
- Library: X on one of the twelve covers of the preview starts that game at once.
- Computers: the PCs (one in full, several in a list) and *Search the network* / *Enter an address*;
  X connects to an online PC or opens the menu of one that is not, square opens the selected PC's menu.
- Settings: one card per category (General, Video, Performance, Controls, Touch, Advanced, Tests),
  each with its main values; X or a tap opens the Settings page on that category, on its first option
  (before, it opened on the category last visited, General at first). *Advanced* says *Default* while
  none of its options that can be changed differs from VitaMoon's starting values. The caption "what
  is set now" is gone.
- Help, a new entry before Quit: four cards and a page (L / R or up / down to change topic). *During a
  stream*: L + R + SELECT (quick menu), START + L + R (pause), START + left (keyboard), the PS button.
  *Touch*: the front screen's mode, the rear pad (L2 / R2 at the top, L3 / R3 below), the corner
  shortcuts. *Adding games*: Sunshine offers only Desktop and Steam Big Picture at first; how to add a
  game in its web page (Applications, Add New, Detached Commands `steam://rungameid/<number>`, Find
  Cover). *Wi-Fi*: power saving and Bluetooth as the Vita reports them, the 2.4 GHz band, a cable for
  the PC.
- Dates under the covers are short ("Yesterday", "5 d ago", "2 wk ago").
- Kept light: the summaries of the settings and the help are read when the home opens or comes back,
  not every frame; up to 20 covers (large card, row, library preview) load one per frame and are freed
  before any other screen; a frame of the home uses at most 7.7% of vita2d's vertex pool (preview count).

### Look

- Eclipse is the theme VitaMoon starts with, and the stars of the menus turn around the moon (Moving
  sky: Medium, one turn in 8 minutes, clockwise). Only a first start (or a settings file without these
  lines) is concerned: settings already saved are kept.

### Tests

- `tools/tests/test_home.c` rewritten for the panels (59 checks: the menu and its six entries, every
  panel's moves, the Settings cards' two rows with a card over two columns, panels changed under the
  cursor, the row's recent games, favourites and the rest). `test_config.c` checks the starting look.
  The preview renders every panel, the Settings page opened from a card, the four Help topics, the
  large card of a PC that is off, and the Wi-Fi warnings, in three languages; the home journeys go
  through the six-entry menu. These screens and the home journeys run clean under AddressSanitizer and
  UBSan.

## 1.1.0-beta.2 "Premier Croissant" (2026-11-17)

A new home screen and a lighter statistics overlay. The *Tests (beta)* options of beta.1 are unchanged.

### Home screen

- A side menu (Home, Library, Computers, Settings, Quit) and, on its right, a preview of the entry
  under the cursor. On Home, a dashboard: the game played last on the PC used last (X starts it at
  once, without the library, or goes back into a paused stream), the PC and its state, the last
  session's figures (with *Statistics in the library*, otherwise the stream's settings), and a strip
  of games (the others played last, then the library's next ones) ending with *See all*.
- The previews: the library's first twelve games, the paired PCs with their state, the main settings
  (video, profile, controller, touch, the *Tests (beta)* options turned on), Quit. X opens the page full
  screen, as before; O comes back to the home, and in the menu O brings the cursor back to Home.
- *Computers* is the former home screen (the PCs, search, address, the advice about Wi-Fi power saving
  and Bluetooth), now a page with a title; Settings and Quit moved to the side menu.
- The home shows a PC's games without asking the PC: the library leaves a small file when it is left,
  `<data folder>/<PC name>/home.txt` (the start of the shelf, the games played last, the covers'
  folder), written only when something changed. Until a PC's library has been opened once with this
  version, the home offers to open it.
- A PC the scan has not seen yet shows *Checking...* for the few seconds a first pass takes, instead
  of *Offline*.
- Starting a game from the home while another one runs on the PC asks first, as the library does.
- Kept light: the files are read when the home opens or comes back, never while it is shown; covers
  load one per frame, 16 at most, and are freed before any other screen opens (a stream needs the
  memory); a frame of the home uses at most 6.4% of vita2d's vertex pool (preview count).

### Statistics overlay

- One line: frames shown per second, receive to screen (ms) and bitrate. Every other figure stays in
  each session's CSV and `.txt`, unchanged.

### Tests

- PC tests of the home's logic (`tools/tests/test_home.c`, 48 checks: cursor, the PC's file, the PC
  shown, the strip). Four journeys start from the home: continue the last game, resume a paused
  stream, a game of the strip, a switch from the game running on the PC. Every state of the home is
  rendered in three languages (the dashboard also in the five themes); these screens and all the
  journeys run clean under AddressSanitizer and UBSan.

## 1.1.0-beta.1 "Premier Croissant" (2026-11-17)

A test version: options to measure before 1.1.0 keeps the best ones, all in a new category,
*Settings > Tests (beta)*, each set to 1.0's behaviour by default. What each one changes and where to
read its effect: [docs/design/tests-1.1.md](docs/design/tests-1.1.md); in French, with the test
protocol: [docs/GUIDE-FR.md](docs/GUIDE-FR.md).

### Tests (beta)

- *Decoder delay mode* (Off, Low, Mode 1, Mode 2, High): the hardware decoder's delay mode, which the
  original Moonlight Vita 1.0 sets to Low on every stream. Weak import, so VitaMoon starts even if a
  system lacks it; the log gives the decoder's answer.
- *Decoder reference frames* (4, 2, 1): 1.0 creates the decoder for 4. Made again with 4 if the
  decoder refuses; the log gives how many the PC's encoder declares.
- *Skip late frames*: after a Wi-Fi freeze, frames over 100 ms late are decoded but not shown, against
  a reference that follows the drift between the PC's clock and the Vita's (tested on a PC).
- *Show frames at once*: with the *Low latency* display, a frame goes on screen without waiting for
  the refresh (8 ms sooner on average; tearing possible).
- *5 ms sound packets*: the PC sends 5 ms of sound per packet instead of 10.

### Measures

- Press-to-picture test: quick menu > *Measure the delay (test page)*, with
  [tools/latency/latency.html](tools/latency/latency.html) full screen on the PC. VitaMoon presses A
  itself 20 times and times the white picture's arrival on its screen, in parts (to the PC and back,
  decoding, display); result on screen and in `stats/latency-<date>.txt`. Its logic is simulated on a
  PC (`tools/tests/test_latency.c`).
- Each sound gap is written in the log with how long ago the last packet came, how many were waiting
  and how many were lost; new statistics columns `late_hidden` and `aud_wait_max_us`, and the tests'
  settings in each session's `.txt`.

### Other changes

- *Settings > Touch > Rear touch pad*: the rear pad can be turned off (on by default, as before). Its
  dead zone stays at 0 by default: the original Moonlight Vita set one of 80 points, then went back to
  0.
- The quick menu shows how long the stream has been running and the battery time the Vita estimates,
  next to the PC's name (the percentage and the clock were already in its top bar).
- The decoder's memory is freed whatever step of its creation failed (a failure between two
  allocations left it behind).
- Documentation: the original repository's 1.0 in [docs/design/forks.md](docs/design/forks.md), and
  advice on Sunshine's `minimum_fps_target` and the PC-side tests in the French guide.

## 1.0.0 "Nouvelle Lune" (2026-11-17)

First version of VitaMoon, a Moonlight client for the PS Vita, from
[xyzz/vita-moonlight](https://github.com/xyzz/vita-moonlight) 0.13.2 (commit `984603b`, kept as the
branch `legacy/vita-moonlight-0.13.2`). It installs next to Moonlight (title ID `VMOON0001`, data in
`ux0:data/vitamoon`). It was prepared through eleven pre-releases on 15 and 16 November, the first
named *Lune*; their detail follows this section, as it was written then.

### Measured on a Vita

Eight sessions on 16 November with Sunshine 2026.914 (1280x720, 60 fps, 10 Mbps, *Smooth* display,
Final Fantasy IX), the longest 34 minutes with the video path of 1.0.0:

- 96 % of the frames are shown while the PC sends 60 a second (57.2 of 59.8 a second);
- 97 ms median from a frame's first packet to its picture on screen, about 60 ms of it the Vita's
  hardware decoder holding 3 to 4 pictures; when the PC sends about 20 frames a second (a still
  screen), about 170 ms;
- no crash and no decoder error; a dozen freezes, from 0.4 s to about 2.7 s, when the Wi-Fi lost
  whole frames, each over with the next key frame.

Known: short gaps in the sound, about 6 a minute in these sessions (cause not found yet); the
press-to-picture delay is not measured. Details and the test plan:
[docs/checkpoints/2026-11-17.md](docs/checkpoints/2026-11-17.md).

### Streaming

- Video and audio decoded off the network threads (dubleyu/vita-moonlight-relay); moonlight-common-c
  updated (upstream `e2722dc`) with a short wait for late or reordered video packets
  (juanjsebgarcia, *Wait for late packets*) and NEON error correction (nanors).
- Display modes through profiles: *Smooth* (one frame per refresh, drawn just in time), *Paced* (at
  the PC's capture cadence), *Lowest latency* (newest frame at once), *Original*.
- *Fast colour decoding*: the GPU converts the decoder's YUV output (juanjsebgarcia: 4.6 → 2.4 ms a
  frame). Decoder catch-up takes back pictures the hardware decoder keeps (method from VitaRPS5).
- Low-latency sound with an adaptive buffer.
- Streaming threads at the highest priority, spread over the three cores; controls read in step with
  the controller; clocks raised and Wi-Fi in performance mode while connecting and streaming; the PC
  asked to capture at the screen's rate (59.94 Hz); 1024-byte video packets; an optimised build.
- **Automatic reconnection** after a Wi-Fi drop or a sleep of the Vita, to the same game, which kept
  running on the PC; it gives up after a minute, or when the game was closed on the PC.
- Starting a game while another runs on the PC offers to quit that one first (NowaLone/vita-moonlight).

### Interface

- A lunar sky behind the menus in five colour themes (Night, Dawn, Aurora, Twilight, Eclipse), whose
  stars can twinkle (on) and turn around the moon (*Moving sky*, off: one turn in 32, 16, 8 or 4
  minutes, either way). Poppins for titles, Inter for text. English, French and Spanish.
- A start-up screen from the first frame: the moon waxes while VitaMoon loads, then becomes its mark
  in the home screen's top bar. Settings open at once.
- Home screen with each PC's state and details, and warnings when Wi-Fi power saving or Bluetooth is
  on. Pairing shows the code and the address of Sunshine's page, can be cancelled, and gives the PC's
  reason when it fails; the Vita pairs under its own nickname.
- Library with cover art and when each game was last played; favourites (SELECT) first, then the
  games last played. The last session's figures are an option (*Statistics in the library*).
- Two-pane settings with an explanation for every option. Resuming after a change that needs a new
  stream offers to restart it.
- A moon that fills at each step while a stream starts or reconnects.
- **In-game quick menu** (L + R + SELECT): back to the game, statistics, keyboard, pause, quit the
  game; the game gets no button while it is open.

### Controls

- Keyboard layout *Text, any PC layout* (the default): typed text arrives as typed, whatever the PC's
  keyboard layout.
- Front touch screen as a trackpad: a tap clicks when lifted in time without moving more than 20
  pixels, as in Moonlight for Android; *Tap to click* sets the time, 100 to 250 ms.
- A pause or the end of a stream releases on the PC every button, stick, click and touch held.

### Logs and statistics

- A log of every run in `ux0:data/vitamoon/logs/vitamoon-<date>.log`, the last 30 runs kept: start-up,
  each PC and stream with its timed steps and how it ended, reconnections, errors, and a health line
  a minute. It is written by a low-priority thread, so a stream never waits for the memory card. The
  logs of the pre-releases (`vitamoon.log`, `vitamoon.1.log` .. `vitamoon.4.log`) are moved there on
  the first start.
- Statistics on screen during play; for each stream a CSV (one line a second) and a summary with
  percentiles, in `ux0:data/vitamoon/stats`, the last 30 streams kept.

### Fixed

Inherited from vita-moonlight 0.13.2 or found on the way, among others: a game the PC refused stayed
"running" for the Vita; pairing could wait without end; a looping network packet could freeze the
search for PCs; a PC's name was used as a folder name without being checked; a settings file that
could not be written closed the app; the menus and the decoder could draw at the same time; buttons
could stay held on the PC after a pause; memory leaks at each PC opened and each library visit. In
1.0.0: the screen refresh count of the statistics files went back by 65536 every 18 minutes.

### Project

- Code, comments and logs in English; documentation in `docs/`, with a French user guide.
- Checked on a PC with AddressSanitizer and UBSan: 349 checks of the logic, every screen rendered in
  three languages and five themes, and 29 journeys through the real menus and connection code
  against an imitation of Sunshine. CI builds, tests and publishes each version.

## 1.0.0-beta.11 "Nouvelle Lune" (2026-11-16)

From the first sessions on a Vita: the library, the trackpad and the menus' sky.

### Added

- **Library: when each game was last played.** Under the title: "Last played today at 19:46 · 7 min"
  (yesterday, 2 to 6 days ago, then the date), or "Never started from this Vita". It replaces the
  figures of the last session, now an option: Settings > General > *Statistics in the library* (off).
- **Library order and favourites.** Favourites first, then the games played from this Vita, the
  most recent first, then the others in the PC's order. SELECT makes the focused game a favourite
  (a star on its cover) or no longer one; favourites are kept by game in `<data>/favorites.txt`.
- **Twinkling stars** (Settings > General, on): each small star of the menus' background brightens
  gently once every 2.5 to 6 s, at its own moment, never all at once and never from one frame to
  the next.
- **Moving sky** (Settings > General, off): the stars turn around the moon, one turn in 32, 16, 8
  or 4 minutes (*Very slow* to *Fast*), clockwise or anticlockwise (*Turning direction*). The
  theme's picture is then drawn without its stars (`assets/bg_<theme>_sky.png`, by
  `tools/make_background.py`) and the app draws them turning: as many and as bright as in the still
  picture at every moment, fewer and dimmer towards the horizon, none over the moon or behind the top
  bar's text. Changing the speed or the direction does not make them jump; the sky only turns while
  the menus are shown and nothing of it is drawn during a stream.
- **Tap to click** (Settings > Touch, trackpad mode): the longest touch that still clicks, 100 to
  250 ms by 50 (250 by default).

### Changed

- **Trackpad: tap and swipe** follow Moonlight for Android (250 ms, 20 pixels): a touch lifted in time
  without moving more than 20 pixels clicks; a touch that moves further moves the pointer at once.
  VitaMoon counted only the time, 100 ms, too short for many taps, and a swipe could not move the
  pointer before it had passed.
- The PS button's description says what it does: one press goes to the PC (Steam's menu, for
  example), two quick presses go to the Vita's home screen.

### Fixed

- **Pointer acceleration 0** ("off" in Settings) went back to 150 at the next start.

### Tests

- `test_library`: the "last played" wording (today, yesterday, days, dates across a new year, a clock
  set back), the library order, the twinkle (bounded, smooth, its own moment for each star), the moving
  sky (its speeds and directions, no jump on a change or after a stream, never over the moon, as much
  light as the still picture at every moment, no star popping in or out) and the tap rule.
  `test_config`: the new settings round trip and are sanitized. 344 PC checks.
- The preview renders the library (scenarios `library`, `library_stats`) and the sky settings
  (`sky_setting`); scenario `sky` with `PREVIEW_SKY_SPEED`, `PREVIEW_SKY_ANTICLOCKWISE` and
  `PREVIEW_TIME_SCALE` (time n times faster) gives videos of the moving sky.
- The journeys follow the new library order (the game last played comes first; the classic menu keeps
  the PC's order), and every preview run starts without favourites.

## 1.0.0-beta.10 "Nouvelle Lune" (2026-11-16)

From the first sessions on a Vita: the start of the app and the first opening of Settings.

### Changed

- **Start-up screen.** VitaMoon opened on a black text screen showing its version for about two
  seconds, then the menus. It now shows the theme's sky from the first frame vita2d can draw, with
  the moon waxing as VitaMoon loads; once everything is loaded the moon becomes the VitaMoon mark,
  which then moves with the name into the top bar of the home screen, where the menus fade in.
  The idea of a start-up animation comes from VitaRPS5 (its logo assembles from particles while it
  loads); the moon, its phases and the move to the top bar are VitaMoon's own.
- **Faster loading.** What loaded one thing after another now overlaps: the network, the controls
  and the PCs are set up on a thread of their own while the menu thread renders the fonts, a slice
  per frame so that the moon keeps moving; the start runs at the clock speeds used while connecting.
  The log records how long each part took and when the home screen appeared
  (`start-up: first frame ... ms after launch; ...`).

### Fixed

- **Settings took a moment to open the first time.** It started and stopped the Vita's video decoder
  for each of the 9 stream sizes, to list those it accepts. This now runs in the background from the
  start of the app; Settings, and the start of a stream (which uses the decoder too), wait for it to
  end. The log records how long it took.

### Tests

- `test_splash`: when the moon changes, that the mark only comes once everything is loaded, that a
  long wait does not make the moon skip its phases, that the mark ends exactly over the top bar's and
  the name where the top bar draws it, and that the name never covers the mark on the way (it did in
  a first version: the test fails on it). 280 PC checks.
- The preview renders the start-up screen from its first frame to the home screen (scenario
  `splash`; `PREVIEW_FRAMES=<folder>` writes every frame, for a video). Every other screen renders
  exactly as in beta.9 (pixel comparison of the 60 French pictures).

## 1.0.0-beta.9 "Nouvelle Lune" (2026-11-16)

A full review after the first tests on a Vita: every journey of a user replayed on a PC through
the real menus, the real connection code and the real libgamestream against an imitation of
Sunshine 2026.914; every module read; static analysis; memory checked.

### Fixed

- **A game the PC refused stayed "running" for the Vita** (inherited from upstream). libgamestream
  recorded the game as running as soon as the PC answered, before reading the answer; Sunshine
  refuses inside a normal answer ("An app is already running", "No running app to resume"). Every
  Play then asked to resume a game that did not run, was refused, and so on, with no way out. The
  game is now recorded only once the PC has accepted it.
- **The library follows the PC.** What runs on the PC is read again each time the library opens: a
  game closed on the PC no longer shows *Resume*, a game started there does.
- **Reconnection gives up when the game was closed on the PC** meanwhile, with a message, instead of
  trying for a minute; it never starts the game again by itself.
- **A paused stream of another game** is ended before a new stream starts (moonlight-common-c runs
  one at a time).
- **The network search could freeze.** Its mDNS reader followed DNS name pointers without limit: a
  packet whose name points to itself, from any device on the network, looped for ever. Names now
  follow 16 pointers at most, inside the packet, and a record longer than its packet ends the
  reading. mdnsniff is now a copy in the repository with this change (it was a submodule, which the
  change could not reach).
- **The PC detection thread of the home screen did not really stop.** It was given 100 ms, then
  deleted while still running, which fails: it went on, next to the following one, sharing the mDNS
  reader and reading the list of PCs while the menus changed it (forget, rename). It now stops
  within a step, is waited for and deleted; the list of PCs is guarded by a lock. The network search
  thread is also deleted every time (one was kept per search) and can be stopped right after it
  starts.
- **The PS button could stay locked in the menus after a stream**: it was unlocked from the menus
  while the input thread could lock it again. Only the input thread locks and unlocks it now.
- **Memory**: the pairing certificate was loaded again, without freeing the previous one, each time a
  PC was opened (a few KB); the list of games at each visit of the library; the display modes, the
  status strings and the stream address at each request; a copy of each refusal message. The
  certificate's text is read within its buffer. Sorting the games no longer allocates, and an empty
  title or mode no longer reads uninitialised memory.
- **A failed start-up** (network, controls) went on without them and crashed later; it now stops
  with a message (the PS button closes the app).
- **Statistics files**: every stream wrote two files that were never deleted (about 1 MB an hour).
  The last 30 streams are kept.

### Tests

- The preview runs **journeys**: the real menus, `src/connection.c` and libgamestream (`client.c`,
  `xml.c`) against `fake_http.c`, which answers as Sunshine 2026.914 does (from its `nvhttp.cpp`), and
  a fake moonlight-common-c that refuses a stream nobody launched. 29 journeys, from opening the PC
  to the end of a game: play, pause, resume, quit, switch game, settings and restart, stream lost
  and reconnected or given up, PC refusing, pairing. Every request to the PC must be expected;
  a wait without drawing for 15 minutes is a hang. They fail on the code before the fixes they
  cover (Play in the library on beta.7, the refused launch). With AddressSanitizer they also check
  for leaks.
- `test_mdns`: a Sunshine answer is understood; pointer loops, every cut of an answer and 20000
  random or damaged packets neither hang nor crash the reader (the original reader hangs).
- `test_misc`: which statistics files are deleted. 240 PC checks.

## 1.0.0-beta.8 "Nouvelle Lune" (2026-11-16)

### Fixed

- **Play in the library did nothing** (seen on the first test on a Vita). Opening a PC leaves the
  session *ready*; it is marked *paired*, the state a stream starts from, only when the classic menu
  (triangle) is built. Since the library became the first screen (Lune 1.0.0-beta.1), Play from it
  started nothing and the library came back. The launch now marks a ready session of a paired PC
  itself, and a press that cannot start a stream is logged and explained instead of ignored.

### Tests

- New preview scenario `play`: opens a paired PC the way the home screen does, then presses X on a
  cover; it fails if the PC is not asked to start the game (it fails on beta.7). The preview's
  `connection_reset()` now changes the session state as the real one does.

## 1.0.0-beta.7 "Nouvelle Lune" (2026-11-16)

Fixes from a review of what the PC preview cannot see: the limits of the Vita and of the network.

### Fixed

- **Pairing could wait without end.** The Vita waited for the code to be typed on the PC with no time
  limit and no way out (inherited from upstream): a PC that went to sleep or a lost Wi-Fi left the
  code on screen for good. The pairing screen now has *Cancel* (O, or X with the buttons swapped),
  and the Vita gives up after 5 min 30 s. Sunshine 2026.914 itself drops a request after 5 minutes
  and says so; VitaMoon now explains that case, and the one where a request from this Vita is still
  waiting on the PC (after a cancel: remove it on Sunshine's PIN page, or wait 5 minutes).
- **The reason of a failed pairing was lost.** After a failure the Vita asks the PC to forget it;
  Sunshine has no such request and answers 404, whose curl message ("HTTP response code said error")
  replaced the PC's own reason on screen.
- **Stack of the stream's display thread**: 64 KB, now 256 KB as moonlight-common-c's threads. That
  thread draws the quick menu and the statistics; rendering a glyph not drawn before took FreeType up
  to 69 KB on a PC (Poppins, through its auto-hinter).
- **Glyphs rendered during play.** The no-break spaces of the French quick menu and the "oe" ligature
  were not among the characters rendered at start-up; the network and sprint icons were rendered the
  first time they showed; a long game name was cut to the quick menu's width by the display thread.
  All of it now happens before the game.

### Tests

- `test_ui`: every character of the translations is among those rendered at start-up (it found the
  no-break spaces). 228 PC checks.
- The PC preview also counts what each frame takes from vita2d's vertex pool, which vita2d does not
  check: peak 9% of it, on the settings screen.
- Pairing cancel and time limit tried on a PC against a server that never answers: cancelled at
  once, limit reached on time, the next request on the same connection runs without the check.

## 1.0.0-beta.6 "Nouvelle Lune" (2026-11-16)

### Fixed

- Changing the theme in *Settings > General* froze the Vita (seen on the first test on a Vita). The
  setting is applied in the middle of a frame that has already drawn the old background: the old
  picture was freed, after a wait for the GPU, while that frame was still open and about to use it.
  It is now freed at the end of the frame, once the GPU has finished with it (`theme_end_frame()`).
  Present since themes came in, 1.0.0-beta.2; the PC preview could not show it, its drawing being
  immediate.
- A settings file that could not be written closed the app at once (inherited from upstream). The
  error is now logged and the app goes on with the settings in memory.

### Tests

- The PC preview's fake vita2d now checks two rules of the Vita's GPU: no wait for the GPU while a
  frame is open, no texture freed before the GPU has finished the frames that drew it. The settings
  scenario changes the theme; beta.5's code fails there. 227 PC checks.

## 1.0.0-beta.5 "Nouvelle Lune" (2026-11-16)

### Fixed

- A PC's name is also the name of the folder holding its pairing keys and settings: it is now checked
  before that folder is renamed, used or emptied. A PC removed from the list could empty another
  folder if its name was empty, `.`, `..` or held a path separator; names announced on the network
  (mDNS) are made plain folder names (forbidden characters become `-`). Inherited from 0.13.2; no
  such name is known to have occurred.
- The list of PCs found on the network is bounded (64): more answers wrote past its end.

### Project

- The repository's branch is `main`, from which CI publishes each version; the development build is
  `vitamoon-main.vpk` ([docs/RELEASING.md](docs/RELEASING.md)).
- Documentation tidied: a current checkpoint with the full test plan for the Vita
  ([docs/checkpoints/2026-11-16.md](docs/checkpoints/2026-11-16.md)), the 15 November report kept
  as it was, editor settings inherited from upstream removed.

## 1.0.0-beta.4 "Nouvelle Lune" (2026-11-16)

### Changed

- Nothing of the new look is prepared or kept during a game. The names the quick menu draws over the
  game (the game's, the PC's) are prepared on the menu thread before the stream, with the title
  font's fallback when the game's name has a character Poppins lacks, so the display thread
  rasterises nothing when the menu first opens. The moon picture (0.6 MB of graphics memory) is freed
  once the full moon is drawn, before the video starts, and before each reconnection try.

## 1.0.0-beta.3 "Nouvelle Lune" (2026-11-16)

### Changed

- A look of VitaMoon's own for the menus, which looked too much like VitaRPS5's:
  - **Lunar sky** behind every menu, in place of the waves: faint stars (none behind the top bar's
    text, fewer towards the horizon), a large faint crescent low on the right, a soft glow on the
    horizon, and one touch per theme (aurora curtains, a warm dawn horizon, a dark disc with its
    corona for Eclipse). Still one picture per theme, drawn once per frame as before
    (`tools/make_background.py`).
  - **Type**: Poppins, the logo's typeface, for the titles, and Inter for the text, in place of Roboto.
    Both are cut down to Latin (with Vietnamese), Greek and Cyrillic by `tools/art/make_fonts.py`: 350 KB
    for the three files against 342 KB for the two Roboto ones. A title with a character Poppins lacks
    (Greek, Cyrillic, a few accented letters) is drawn in Inter. Glyphs are still prepared at start-up
    for every size.
  - **The waiting moon**, in place of the "Starting stream..." box that stayed on screen until the game
    appeared: contacting a PC and starting a stream show a moon that fills at each stage of the start,
    the stage written under it, and is full, the VitaMoon mark, as the video starts. The reconnection
    screen shows it filling over the minute of tries. Pictures are drawn on the menu thread, at most
    one per 50 ms and never once the video thread may draw; the log says how many and how long
    (`waiting moon: N pictures drawn in M ms`), to compare start times with beta.2.

## 1.0.0-beta.2 "Nouvelle Lune" (2026-11-16)

### Identity

- Named **VitaMoon**, with a new logo (a disc with a V cut out of its top, in the phases of the moon)
  drawn by `tools/art/make_brand.py`: LiveArea bubble, gate and background, the mark in the menus' top
  bar, the README logo and the GitHub preview image. The LiveArea background no longer uses the
  photograph inherited from vita-moonlight.
- Own title ID `VMOON0001` and data folder `ux0:data/vitamoon`. On its first start VitaMoon moves
  Lune's folder (`ux0:data/lune`) to its own, with the paired PCs, settings, statistics and logs; the
  old Lune bubble can be deleted. VPKs are named `vitamoon-<version>.vpk`.

### Added

- Automatic reconnection: a stream lost to a Wi-Fi drop or to a sleep of the Vita starts again on its
  own, on the same game, which kept running on the PC. VitaMoon waits for the Wi-Fi, tries every 3 s for
  a minute and can be cancelled; it stops after three streams in a row lost within 20 s. Option
  *Settings > General > Reconnect automatically*, on by default (`src/reconnect.h`).
- In-game quick menu, L + R + SELECT during a stream: back to the game, statistics on screen, keyboard,
  pause (VitaMoon's menus), quit the game (asked twice), with the Wi-Fi, battery and clock of the Vita.
  It is drawn over the live picture; the game keeps running and receives no button until the menu is
  closed and every button released (`src/gui/quickmenu.c`, state machine tested on a PC).
- Five colour themes for the menus, *Settings > General > Theme*: Night (the former look), Dawn,
  Aurora, Twilight, Eclipse; each with its own background. The idea of a few presets comes from
  VitaRPS5; the palettes are VitaMoon's own (`src/gui/theme.c`, `tools/make_background.py`).
- A log on every run, `ux0:data/vitamoon/vitamoon.log` (the four previous runs kept as
  `vitamoon.1.log` to `vitamoon.4.log`): start-up and device state, each PC and its Sunshine version, each stream (settings,
  timed start stages, video, audio and controller set-up, how and when it ended), reconnections, quick
  menu, errors, and one health line per minute of play. Lines are written by a low-priority thread
  from a memory ring, so no stream thread waits for the memory card; repeated lines are folded and
  floods bounded (`src/log.c`, pure part tested on a PC). VitaRPS5 also writes its log from a queue.
- Starting a game while another runs on the PC now offers to quit that one and start the new one,
  instead of asking to quit it first (NowaLone/vita-moonlight).
- Keyboard layout *Text, any PC layout*, the default for new settings: what is typed on the Vita's
  keyboard is sent as characters (UTF-8), so it arrives right whatever the PC's keyboard layout (a US
  key position on a French AZERTY PC gave another letter). The PC layouts stay for games that read
  keys (NowaLone/vita-moonlight sends text too).

### Changed

- *Save a debug log* becomes *Detailed log*: it adds the detail lines to the log, which is always
  written, and no longer slows the stream (the old one wrote each line to the card from the thread
  that logged it).
- *Let the PC adjust game settings* becomes *Let the PC adapt its screen*: with Sunshine, this option
  ("Optimize game settings" in Moonlight) is what lets the PC switch its screen to the stream's
  resolution; the old help said it only mattered for GeForce Experience.
- HTTP requests are logged without their query, which holds the client's identifiers and the stream key.

## 1.0.0-beta.1 "Nouvelle Lune" (2026-11-15)

First version of Lune, from [xyzz/vita-moonlight](https://github.com/xyzz/vita-moonlight) 0.13.2
(commit `984603b`, kept as the branch `legacy/vita-moonlight-0.13.2`).
Built and tested on a PC; not yet measured on a Vita
([checkpoint report](docs/checkpoints/2026-11-15.md)).

### Identity

- Named Lune, with its own title ID (`LUNE00001`), data folder (`ux0:data/lune`) and LiveArea icon:
  it installs next to Moonlight instead of replacing it. PCs must be paired again.

### Streaming

- Video and audio decoded on moonlight-common-c's decoder threads: the network threads no longer wait
  for the decoder, the screen or the audio output (dubleyu/vita-moonlight-relay).
- moonlight-common-c updated to upstream e2722dc and copied into the repository with three patches:
  wait for late or reordered video packets (juanjsebgarcia, *Wait for late packets*, 20 ms), its
  setting, and Vita hooks (thread priority and core, 512-packet receive queue, FEC and out-of-order
  counters). NEON error correction (nanors).
- Display modes: *Smooth* (one frame per refresh, drawn just in time), *Paced* (at the PC's capture
  cadence with an adaptive anchor), *Lowest latency* (newest frame at once), *Direct* (original);
  profiles *Smooth*, *Paced*, *Lowest latency*, *Original*.
- *Fast colour decoding*: YUV output converted by the GPU (juanjsebgarcia: 4.6 → 2.4 ms per frame).
- Decoder catch-up: takes back the pictures the hardware decoder keeps, each a frame of delay
  (method from VitaRPS5).
- Low-latency sound with an adaptive buffer; classic sound with alternating blocks and a 60 ms
  catch-up after stalls.
- Streaming threads at the highest priority and spread over the three cores (*Spread work over the
  cores*, dubleyu/vita-moonlight-relay); input, motion, statistics and cover downloads as pthreads.
- Controls read once per controller sample (*Read the controls in step with the Vita*, juanjsebgarcia).
- Clocks raised while connecting and streaming, with the Wi-Fi in performance mode; the PC asked to
  capture at the screen's exact rate (59.94 Hz).
- Video packets of 1024 bytes by default (juanjsebgarcia's measurement), 1200 and 1392 available; the
  setting is now read back (it never was).
- 8 MiB network memory pool (1 MiB before).
- Release build optimised (-O2): everything, the streaming library included, was built at -O0.

### Interface

- New theme (Roboto, ocean background), home screen with the state of each PC and its details,
  game library with cover art and the last session's figures, two-pane settings with an explanation
  for every option, pairing screen with the code and the address of Sunshine's page.
- English, French and Spanish (*Settings > General > Language*).
- Warnings on the home screen when Wi-Fi power saving or Bluetooth is on.
- Resuming after a change to a setting that needs a new stream offers to restart it; the game keeps
  running on the PC.
- The Vita pairs under its own nickname instead of "roth".

### Statistics

- Overlay during the stream; per session a CSV (one line per second, about 60 columns) and a summary
  with the settings, the Wi-Fi state and percentiles over the session.

### Fixes

- The menus and the decoder thread could draw at the same time at a pause in direct display mode.
- The end of a stream could be handled twice at once (PC-side end and menus).
- Quitting the game from the pause dropped back to the home screen.
- A 5th or 6th finger on the front touch screen wrote past an array.
- A failed SPS rewrite corrupted the decoder's input; the SPS now passes through unchanged.
- A pause or the end of a stream now releases buttons, sticks, mouse buttons and touches held on the
  PC (pointer fix from dubleyu/vita-moonlight-relay); clocks are restored when a paused stream ends.
- Pairing errors reported as 1 instead of their code; the audio port leaked once per stream; a
  double `fclose` at start-up when the data folder falls back; unbounded `sscanf` in mapping files;
  HTTP requests without a time limit; settings files with out-of-range values (now reset).

### Project

- Code, comments and logs in English; documentation in `docs/`, French user guide.
- Removed code that nothing called: the customisable hotkeys module of 0.13.2 (its menu was never
  reachable and its shortcuts were never checked during a stream), the old LiveArea template.
- PC tests (pacing simulations, settings file, SPS rewrite, helpers) with AddressSanitizer and UBSan,
  run by CI; interface preview rendering every screen in three languages.
- CI builds every branch, runs the tests and publishes a VPK with a fixed link.

## Before this project

The history of the Vita port up to 0.13.2 is in
[xyzz/vita-moonlight's changelog](https://github.com/xyzz/vita-moonlight/blob/vita/CHANGELOG.md).
