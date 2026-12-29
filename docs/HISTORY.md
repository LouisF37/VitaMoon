# The journey of VitaMoon

Every version since the project began, betas included: what it brought, what its tests showed, and what
that led to. *En français : [HISTORIQUE.md](HISTORIQUE.md).*

VitaMoon is made by Louis, who decides, plays and measures on his PS Vita, and by Claude, who writes the
code. Each version answers what the one before it showed: that is the thread to follow here.

- **To use the app**: [the guide](GUIDE.md).
- **In detail**: [CHANGELOG.md](../CHANGELOG.md) has the full notes of each version.
- **To download**: the [Releases page](https://github.com/LouisF37/VitaMoon/releases) has one page per
  version, betas included.
- **The figures behind the choices**: [tests of 1.1 to 1.6](design/tests-1.1.md), [tests of
  1.7](design/tests-1.7.md), [tests of 2.0](design/tests-2.0.md).

## At a glance

<!-- table -->
| Version | Date | In a word |
|---|---|---|
| [2.1.0-beta.2](#210-beta2-the-one-to-install) | 29 December 2026 | The one to install |
| [2.1.0-beta.1](#210-beta1-all-that-was-left-on-the-list) | 29 December 2026 | All that was left on the list |
| [2.0.0-rc.4](#200-rc4-the-sound-and-the-screens-as-they-should-be) | 27 December 2026 | The sound, and the screens as they should be |
| [2.0.0-rc.3](#200-rc3-the-code-read-again) | 26 December 2026 | The code read again |
| [2.0.0-rc.2](#200-rc2-the-pairing-left-alone) | 25 December 2026 | The pairing left alone |
| [2.0.0-rc.1](#200-rc1-the-version-candidate-of-20) | 25 December 2026 | The version candidate of 2.0 |
| [2.0.0-beta.2](#200-beta2-one-app-from-end-to-end) | 25 December 2026 | One app from end to end |
| [2.0.0-beta.1](#200-beta1-the-engine-of-20) | 25 December 2026 | The engine of 2.0 |
| [1.7.0-rc.1](#170-rc1-the-version-candidate-of-17) | 22 December 2026 | The version candidate of 1.7 |
| [1.7.0-beta.4](#170-beta4-the-two-step-decoder-on-by-default) | 13 December 2026 | The two-step decoder, on by default |
| [1.7.0-beta.3](#170-beta3-the-lost-pictures-found-again) | 13 December 2026 | The lost pictures, found again |
| [1.7.0-beta.2](#170-beta2-the-two-step-decoder) | 12 December 2026 | The two-step decoder |
| [1.7.0-beta.1](#170-beta1-the-decoder-first-attempt) | 11 December 2026 | The decoder, first attempt |
| [1.6.0-beta.4](#160-beta4-what-the-week-settled) | 6 December 2026 | What the week settled |
| [1.6.0-beta.3](#160-beta3-measures-for-a-week-of-tests) | 28 November 2026 | Measures for a week of tests |
| [1.6.0-beta.2](#160-beta2-where-the-vita-is) | 22 November 2026 | Where the Vita is |
| [1.6.0-beta.1](#160-beta1-playing-away-from-home) | 22 November 2026 | Playing away from home |
| [**1.5.0**](#150-the-new-home-screen-final) | 22 November 2026 | The new home screen, final |
| [1.1.0-beta.4](#110-beta4-bigger-covers) | 19 November 2026 | Bigger covers |
| [1.1.0-beta.3](#110-beta3-the-home-screen-reworked) | 18 November 2026 | The home screen reworked |
| [1.1.0-beta.2](#110-beta2-a-new-home-screen) | 17 November 2026 | A new home screen |
| [1.1.0-beta.1](#110-beta1-five-options-to-measure) | 17 November 2026 | Five options to measure |
| [**1.0.0**](#100-the-first-final-version) | 17 November 2026 | The first final version |
| [1.0.0-beta.11](#100-beta11-last-played-and-favourites) | 16 November 2026 | Last played and favourites |
| [1.0.0-beta.10](#100-beta10-a-start-up-screen) | 16 November 2026 | A start-up screen |
| [1.0.0-beta.9](#100-beta9-every-journey-replayed-on-a-pc) | 16 November 2026 | Every journey replayed on a PC |
| [1.0.0-beta.8](#100-beta8-play-starts-the-game) | 16 November 2026 | Play starts the game |
| [1.0.0-beta.7](#100-beta7-a-pairing-that-can-be-cancelled) | 16 November 2026 | A pairing that can be cancelled |
| [1.0.0-beta.6](#100-beta6-the-freeze-on-a-change-of-theme) | 16 November 2026 | The freeze on a change of theme |
| [1.0.0-beta.5](#100-beta5-pc-names-checked) | 16 November 2026 | PC names checked |
| [1.0.0-beta.4](#100-beta4-nothing-of-the-menus-during-a-game) | 16 November 2026 | Nothing of the menus during a game |
| [1.0.0-beta.3](#100-beta3-the-lunar-sky) | 16 November 2026 | The lunar sky |
| [1.0.0-beta.2](#100-beta2-named-vitamoon) | 16 November 2026 | Named VitaMoon |
| [1.0.0-beta.1](#100-beta1-the-first-version-named-lune) | 15 November 2026 | The first version, named Lune |
<!-- /table -->

*Beta*: published to be tried, some things may change. *rc* (version candidate): what the final version
should be. The names are the phases of the moon, in French.

## The delay on the Vita's side

From the first packet of a picture to the screen, median, Final Fantasy IX at 60 frames a second. The
network, the PC and the game come on top.

| Version | Smooth | Lowest latency | What changed |
|---|---|---|---|
| 1.0.0 (1280 x 720) | 97 ms | not measured | |
| 1.6.0-beta.3 (960 x 544 from here on) | 86 ms | 70 ms | a smaller picture |
| 1.7.0-beta.1 | 65 to 75 ms | 56 ms | spaced calls to the decoder |
| 1.7.0-beta.3 | 41 ms | 28 ms | two-step decoder |
| 1.7.0-rc.1 | 41 ms | 28 ms | both always on |

## Version by version

<!-- versions -->
### 2.1 "Pleine Lune": finished, and at your hand

#### 2.1.0-beta.2: The one to install

29 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.1.0-beta.2) · [full notes](../CHANGELOG.md#210-beta2-pleine-lune-2026-12-29) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v2.1.0-beta.1...v2.1.0-beta.2)

All of 2.1.0-beta.1, without its fault: the stream no longer starts again for nothing. The update from the app installs itself. A picture that stops comes back by itself. Games start sooner. Buttons of your own, a louder sound if you want it, battery warnings, the menus in two layouts, and three things to try in Advanced, off by default.

#### 2.1.0-beta.1: All that was left on the list

29 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.1.0-beta.1) · [full notes](../CHANGELOG.md#210-beta1-pleine-lune-2026-12-29) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.4...v2.1.0-beta.1)

The update from the app installs itself, and gives the old version back if the new one does not start. A picture that stops comes back by itself. Games start sooner. Buttons of your own, for all the games or for one. A louder sound if you want it. Battery warnings during the game. The menus in two layouts, Classic or Plain. And three things to try in Advanced, off by default, with a test that says whether they help.

**What it showed:** Not to be installed. Read again the same day, before it was played: the watch for a picture that stops could take pictures that come for stopped ones, one millisecond out, and start the stream again for nothing. Corrected in 2.1.0-beta.2, which has all the rest.

### 2.0 "Pleine Lune": one app from end to end

#### 2.0.0-rc.4: The sound, and the screens as they should be

27 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.4) · [full notes](../CHANGELOG.md#200-rc4-pleine-lune-2026-12-27) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.3...v2.0.0-rc.4)

Far fewer gaps in the sound: VitaMoon keeps ahead what the network asked for in the last quarter of an hour, by itself. The screens are put right: outlines that show, lists that stop at a whole row, a card as tall as its text that lets the sky through, hints that no longer move. Large text enlarges every text. The Sessions count the gaps in the sound. The Paced display is gone.

**What it showed:** The sound is right: 2 gaps in nearly two hours, against 180 in 48 minutes with rc.3, and not one picture lost. The update from the app did not work: it said the card was full with 23 GB free, and a step was missing behind that. The picture sometimes shows small squares, for want of bitrate.

#### 2.0.0-rc.3: The code read again

26 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.3) · [full notes](../CHANGELOG.md#200-rc3-pleine-lune-2026-12-26) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.2...v2.0.0-rc.3)

The same as rc.2, with eleven defects corrected: forgetting a PC could delete another one's pairing, a file being saved could be lost, a key could stay held down on the PC. VitaMoon waits longer for a PC over the Internet, and a game starts without waiting for the list of games.

**What it showed:** The first 2.0 to run on a Vita. The PC is still paired, a game starts a second sooner than with 1.7, just as smooth: 7 pictures lost in 48 minutes. But the sound broke up 180 times, nearly always in four moments ten minutes apart, and the photos showed outlines that a Vita does not draw, lists that went too low and a text size that changed nothing.

#### 2.0.0-rc.2: The pairing left alone

25 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.2) · [full notes](../CHANGELOG.md#200-rc2-pleine-lune-2026-12-25) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.1...v2.0.0-rc.2)

The same as rc.1, but for the pairing with the PC. Its key is no longer encrypted and is never replaced: going back to 1.7 keeps the PC paired, and a key that cannot be read is said instead of being made again.

**What it showed:** A reading of the whole code, before any return from a Vita, found eleven defects, one of which could delete the pairing of another PC: they are corrected in rc.3.

#### 2.0.0-rc.1: The version candidate of 2.0

25 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.1) · [full notes](../CHANGELOG.md#200-rc1-pleine-lune-2026-12-25) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-beta.2...v2.0.0-rc.1)

VitaMoon updates itself from Help, About. A larger text, a quicker opening, a game that starts a little sooner. A game can be hidden, a bad session lowers the bitrate of its game with one button, and its report goes to a phone through a QR code. The sections fade into each other, with soft sounds.

**What it showed:** Not tried on a Vita. Read again with play over the Internet in mind, it showed two ways to lose the pairing with the PC: rc.2 followed the same day, and is the one to install.

#### 2.0.0-beta.2: One app from end to end

25 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-beta.2) · [full notes](../CHANGELOG.md#200-beta2-pleine-lune-2026-12-25) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-beta.1...v2.0.0-beta.2)

The whole interface made again: one screen with five sections (Games, PC, Sessions, Settings, Help), the same buttons everywhere, everything also by touch, a guided first launch with a connection test, a start in four steps that can be cancelled, settings for one game, a rating for each session, and half of the settings gone or moved to Advanced.

**What it showed:** Checked on a PC only. The version candidate, which holds all of it, followed the same day: it is the one to try on the Vita.

#### 2.0.0-beta.1: The engine of 2.0

25 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-beta.1) · [full notes](../CHANGELOG.md#200-beta1-pleine-lune-2026-12-25) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-rc.1...v2.0.0-beta.1)

Lighter frames, a lost full picture asked for again sooner, an option to keep going after a loss, the connection restarted from the quick menu, the pairing key encrypted, and a clean-up of the code. The menus follow in beta.2.

**What it showed:** Checked on a PC only. The menus followed the same day: both are to be tried on the Vita together, the game first with what beta.1 changed.

### 1.7 "Premier Quartier": the decoder

#### 1.7.0-rc.1: The version candidate of 1.7

22 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-rc.1) · [full notes](../CHANGELOG.md#170-rc1-premier-quartier-2026-12-22) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.4...v1.7.0-rc.1)

The keyboard opens, no test option is left, a game starts a little sooner from the home screen, and each stream leaves one file to send.

**What it showed:** There is no final 1.7: a review of the whole app (menus that repeat themselves, buttons that change role from one page to another) led straight to 2.0.

#### 1.7.0-beta.4: The two-step decoder, on by default

13 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.4) · [full notes](../CHANGELOG.md#170-beta4-premier-quartier-2026-12-13) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.3...v1.7.0-beta.4)

The two-step decoder is on by default. One test left, Adaptive Smooth, for uneven Wi-Fi.

**What it showed:** About nine hours of play: Adaptive Smooth has no effect. The on-screen keyboard did not open.

#### 1.7.0-beta.3: The lost pictures, found again

13 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.3) · [full notes](../CHANGELOG.md#170-beta3-premier-quartier-2026-12-13) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.2...v1.7.0-beta.3)

The two-step decoder waits for its picture before taking the next frame. The summary is also written at the pause.

**What it showed:** 41 ms instead of 68 with the Smooth display, 28 instead of 56 with Lowest latency, and 0.5 % of the pictures lost.

#### 1.7.0-beta.2: The two-step decoder

12 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.2) · [full notes](../CHANGELOG.md#170-beta2-premier-quartier-2026-12-12) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.1...v1.7.0-beta.2)

Spaced calls become the default. A new test: feed the decoder with one call, read the picture with another, as soon as it is ready.

**What it showed:** 37 ms instead of 71 to 76, but one picture in ten was overwritten before being seen.

#### 1.7.0-beta.1: The decoder, first attempt

11 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.1) · [full notes](../CHANGELOG.md#170-beta1-premier-quartier-2026-12-11) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.4...v1.7.0-beta.1)

Three options aimed at the pictures the decoder keeps. Settings open at once and say what the tests measured; the display changes from the quick menu; a readable connection warning.

**What it showed:** Spacing the calls works: 2.1 pictures kept instead of 3.2, 17 to 20 ms less. Frames without timestamps and 848 x 480 bring nothing.

### 1.6 "Premier Croissant": away from home, and measuring

#### 1.6.0-beta.4: What the week settled

6 December 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.4) · [full notes](../CHANGELOG.md#160-beta4-premier-croissant-2026-12-06) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.3...v1.6.0-beta.4)

The options that brought nothing are gone, with the original display. A trace of every frame for five minutes, and two options against Wi-Fi freezes.

**What it showed:** The traces gave the cause of the delay: two calls to the decoder too close together leave one more picture inside it.

#### 1.6.0-beta.3: Measures for a week of tests

28 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.3) · [full notes](../CHANGELOG.md#160-beta3-premier-croissant-2026-11-28) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.2...v1.6.0-beta.3)

Nothing changes in the stream. The files of each session say where the time goes: network, PC, decoder, screen, controls; the delay in game is measured on the button presses.

**What it showed:** 960 x 544 costs a frame less than 1280 x 720. Full clock speeds, 5 ms sound packets and the decoder's delay modes bring nothing.

#### 1.6.0-beta.2: Where the Vita is

22 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.2) · [full notes](../CHANGELOG.md#160-beta2-premier-croissant-2026-11-22) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.1...v1.6.0-beta.2)

The PC is asked again at each pass whether it is on the same network, so the state shown is the right one, both ways.

**What it showed:** Before changing anything about the delay, it had to be measured better.

#### 1.6.0-beta.1: Playing away from home

22 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.1) · [full notes](../CHANGELOG.md#160-beta1-premier-croissant-2026-11-22) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.5.0...v1.6.0-beta.1)

A Home or Away connection, each with its address and its bitrate. The Internet address of the PC fills itself.

**What it showed:** At home, the app believed it was away.

### 1.5 "Premier Croissant": the new home screen

#### 1.5.0: The new home screen, final

22 November 2026 · **final** · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.5.0) · [full notes](../CHANGELOG.md#150-premier-croissant-2026-11-22) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.4...v1.5.0)

The four betas of 1.1, rounded covers, and a selection frame that shows on any cover.

**What it showed:** The menus were in place. Two subjects were left: playing away from home, and the delay.

### 1.1 "Premier Croissant": towards the new home screen

#### 1.1.0-beta.4: Bigger covers

19 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.4) · [full notes](../CHANGELOG.md#110-beta4-premier-croissant-2026-11-19) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.3...v1.1.0-beta.4)

Bigger covers on the home screen and in the library.

**What it showed:** The selection frame got lost on light covers.

#### 1.1.0-beta.3: The home screen reworked

18 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.3) · [full notes](../CHANGELOG.md#110-beta3-premier-croissant-2026-11-18) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.2...v1.1.0-beta.3)

One thing selected at a time, clearly shown; the right arrow enters each preview; a Help page. Eclipse becomes the starting theme.

**What it showed:** The covers were too small to be read on the Vita's screen.

#### 1.1.0-beta.2: A new home screen

17 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.2) · [full notes](../CHANGELOG.md#110-beta2-premier-croissant-2026-11-17) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.1...v1.1.0-beta.2)

A side menu with a preview of each page, the last game one press away. The statistics over the game fit on one line.

**What it showed:** On the Vita, one could not tell what was selected.

#### 1.1.0-beta.1: Five options to measure

17 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.1) · [full notes](../CHANGELOG.md#110-beta1-premier-croissant-2026-11-17) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0...v1.1.0-beta.1)

Five options for the decoder, the display and the sound, all off, and a test that measures the time from a press to the picture.

**What it showed:** The options stayed for the weeks of tests that followed. Meanwhile, the home screen no longer fitted the app.

### 1.0 "Nouvelle Lune": an app of its own

#### 1.0.0: The first final version

17 November 2026 · **final** · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0) · [full notes](../CHANGELOG.md#100-nouvelle-lune-2026-11-17) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.11...v1.0.0)

Everything above, with one log per launch.

**What it showed:** 97 ms on the Vita's side, about 60 of them spent waiting inside its video decoder; short gaps in the sound. Finding out why became the subject of the next versions.

#### 1.0.0-beta.11: Last played and favourites

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.11) · [full notes](../CHANGELOG.md#100-beta11-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.10...v1.0.0-beta.11)

Favourites, then the games played last, with when. Tap to click on the touch screen. Stars that twinkle and turn around the moon.

**What it showed:** A session of 34 minutes without a crash: ready for a first final version.

#### 1.0.0-beta.10: A start-up screen

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.10) · [full notes](../CHANGELOG.md#100-beta10-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.9...v1.0.0-beta.10)

The sky and a growing moon from the first instant; Settings open at once.

**What it showed:** The library needed an order that follows what is really played.

#### 1.0.0-beta.9: Every journey replayed on a PC

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.9) · [full notes](../CHANGELOG.md#100-beta9-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.8...v1.0.0-beta.9)

29 journeys through the real menus and connection code, against an imitation of Sunshine, and the faults they found: a refused game that stayed running, a search that could freeze, memory leaks.

**What it showed:** First figures on a Vita: 94 to 98 % of the pictures shown. The start of the app and the first opening of Settings felt slow.

#### 1.0.0-beta.8: Play starts the game

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.8) · [full notes](../CHANGELOG.md#100-beta8-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.7...v1.0.0-beta.8)

Play in the library starts the stream again; a press that cannot start one says why.

**What it showed:** Such a fault had to be caught before the Vita: every journey of a user needed a test.

#### 1.0.0-beta.7: A pairing that can be cancelled

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.7) · [full notes](../CHANGELOG.md#100-beta7-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.6...v1.0.0-beta.7)

Pairing can be cancelled and gives the PC's reason when it fails. No character is drawn for the first time during a game.

**What it showed:** On the Vita, Play in the library did nothing.

#### 1.0.0-beta.6: The freeze on a change of theme

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.6) · [full notes](../CHANGELOG.md#100-beta6-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.5...v1.0.0-beta.6)

The old background is freed once the picture that uses it is finished. The PC preview now enforces this rule of the Vita.

**What it showed:** What else could the PC preview not see? The limits of the Vita and of the network were reviewed.

#### 1.0.0-beta.5: PC names checked

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.5) · [full notes](../CHANGELOG.md#100-beta5-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.4...v1.0.0-beta.5)

A PC's name is checked before its folder is used or emptied, and the list of PCs found on the network is bounded.

**What it showed:** First test on a real Vita: changing the theme froze it.

#### 1.0.0-beta.4: Nothing of the menus during a game

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.4) · [full notes](../CHANGELOG.md#100-beta4-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.3...v1.0.0-beta.4)

Everything the quick menu draws is prepared before the stream, and the moon's picture is freed before the video starts.

**What it showed:** Reading the code again showed that a PC's name was used as a folder name without being checked.

#### 1.0.0-beta.3: The lunar sky

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.3) · [full notes](../CHANGELOG.md#100-beta3-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.2...v1.0.0-beta.3)

A sky of its own behind the menus, Poppins and Inter for the texts, a moon that fills while a stream starts.

**What it showed:** The new look must cost nothing during a game.

#### 1.0.0-beta.2: Named VitaMoon

16 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.2) · [full notes](../CHANGELOG.md#100-beta2-nouvelle-lune-2026-11-16) · [code changes](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.1...v1.0.0-beta.2)

The name and the logo, automatic reconnection after a Wi-Fi drop or a sleep, the in-game quick menu (L + R + SELECT), five colour themes, a log at every run.

**What it showed:** The menus still looked too much like VitaRPS5's.

#### 1.0.0-beta.1: The first version, named Lune

15 November 2026 · [download](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.1) · [full notes](../CHANGELOG.md#100-beta1-nouvelle-lune-2026-11-15) · [code changes](https://github.com/LouisF37/VitaMoon/compare/legacy/vita-moonlight-0.13.2...v1.0.0-beta.1)

An app of its own next to Moonlight. Pictures decoded away from the network, three displays (Smooth, Paced, Lowest latency), a sound buffer that adapts, new menus, statistics for each session, 129 tests on a PC.

**What it showed:** Nothing had run on a Vita yet. The app needed a name and a look of its own.
<!-- /versions -->

### Where it all started: vita-moonlight 0.13.2

VitaMoon started on 14 November 2026 from the PS Vita port of Moonlight Embedded, in the version
published by AorsiniYT that month. That code is kept untouched in the branch
[`legacy/vita-moonlight-0.13.2`](https://github.com/LouisF37/VitaMoon/tree/legacy/vita-moonlight-0.13.2).
What came from other projects is listed in [design/forks.md](design/forks.md).

## The choices that hold

| Choice | Since | What it rests on |
|---|---|---|
| *Smooth* display by default | 1.0.0 | 57 new pictures a second against 46 to 51 with *Lowest latency*; the 10 to 16 ms between them are not felt |
| 960 x 544, automatic bitrate (8 Mbps) | 1.6.0-beta.4 | one picture less of delay than 1280 x 720, a third of the losses; 10 Mbps shows no better |
| Spaced calls and two-step decoder, always on | 1.7.0-rc.1 | 41 ms instead of 86 in all |
| 60 pictures may wait for the decoder | 1.7.0-beta.1 | the pictures of a Wi-Fi freeze arrive together: none is thrown away |
| Usual clock speeds | 1.6.0-beta.4 | the highest ones bring nothing one can see, and use more battery |
| Away from home, straight to the PC | 1.6.0-beta.1 | no program to install on the PC; the box opens the ports |
| Eclipse theme | 1.1.0-beta.3 | the look that suits VitaMoon best |
| An app of its own, still marked as a fork on GitHub | 1.0.0-beta.2 | it installs next to Moonlight, and shows where it comes from |

## Tried and set aside

| What | When | Why |
|---|---|---|
| The decoder's delay modes, fewer reference frames | 1.1.0-beta.1 to 1.6.0-beta.3 | refused by the Vita, or no effect |
| 5 ms sound packets | 1.1.0-beta.1 to 1.6.0-beta.3 | the sound cuts at each Wi-Fi freeze |
| The original display | 1.0.0 to 1.6.0-beta.3 | a little worse than *Lowest latency* |
| Skipping late frames, stronger catch-up | 1.1.0-beta.1 to 1.7.0-beta.3 | made useless by the longer queue and the two-step decoder |
| Frames without timestamps, 848 x 480 | 1.7.0-beta.1 | no gain, and a softer picture for the second |
| Adaptive Smooth | 1.7.0-beta.4 | no effect over 4 hours of play |
| Pictures shown without waiting for the refresh | 1.1.0-beta.1, still in *Advanced* | 9 ms less, but pictures cut in two |
| A tighter Smooth display | proposed for 2.0 | about 5 ms less, for 4 fewer pictures a second |

## How this page is kept

The table and the entries above are made by `python3 tools/dev/history.py` from
[history/versions.json](history/versions.json), one entry per version, in English and French. The
releases pages are made from the same entries and the changelog. The tests fail when a version has no
entry, no changelog section, or when this page is not up to date: no version can be published without
its history ([RELEASING.md](RELEASING.md)).
