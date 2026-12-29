# Tests of 2.1

What to look at in each beta of 2.1, and where to read it. Filled in as the results come.

## 2.1.0-beta.1

Published on 29 December 2026 and replaced the same day, before it was played: the watch for a picture that stops could
start the stream again for nothing ([the notes](../../CHANGELOG.md#210-beta2-pleine-lune-2026-12-29)). What it had to show
is now asked of beta.2.

## 2.1.0-beta.2

Published on 29 December 2026: beta.1 without that fault. Checked on a PC only. Everything that touches the delay is off by default, so that a first
session compares with 2.0.0-rc.4 as it is.

### In this order, on the Vita

| What | How | Where to read it |
|---|---|---|
| The pairing | open VitaMoon after the installation | the PC opens without a code; settings, favourites and sessions are there |
| An ordinary session | 20 minutes of a game, nothing changed in the settings | *Sessions*: as good as with rc.4, with its battery and its *Connected in*; the report of the session |
| No start for nothing | the same session | the picture never goes back to the reconnection screen by itself; no log line `started again, once` |
| A start | leave the game, start another one within 30 s | log line `answered N ms ago: not asked again`; `N ms from the press to the first picture`, part by part; `stats/starts.csv` |
| Triangle | in a game that uses the touch pad of a PlayStation controller | it does what it says, and nothing else |
| The plain layout | *Settings > Look > Layout* | by eye: L and R from everywhere; which of the two to keep |
| *Test an option* > *Decoder's signal* | ten minutes of the same game | the verdict when leaving the game; log lines `decoder's signal: N waits`, `test`, `verdict` |
| *Test an option* > *Direct display* | the same, *Smooth*, 960 x 544, statistics off; **look at the picture in scenes that scroll sideways** | the verdict; log line `direct display: N pictures given to the screen, N drawn, N late`; a picture cut in two: turn it off, it will be removed |
| Tasks at rest | off then on, 20 minutes each, only if something freezes | battery used in *Sessions*; the threads' times in the report |
| The update from the app | with the next version | everything: the room said, the download, the installation, the new start |

### What was checked on a PC

| | How |
|---|---|
| The update, and the way back | `test_update.c`: a full card, a folder that cannot be written, a cut at each step of the way there and of the way back, two starts without a first screen |
| Tasks at rest | `test_waits.c`: the waits of the stream's library over an imitation of the kernel's locks, 18 million messages from thread to thread, none lost; one missing wake-up put there on purpose is seen. VitaPlay, the PS5 client, waits this way on the Vita already |
| A picture that stops | `test_misc.c`; the journey `j_frozen`: asked for, started again, and not a third time |
| Pictures that come, not taken for stopped | `test_misc.c`: 200 games of 20 minutes on the sums of the app; `test_video.c`. Both fail on the code of beta.1 |
| The display and the statistics together | `test_video.c`: `vita.c` and `stream_stats.c` as they are, in real time, over a model of the screen, the graphics chip and the decoder: eight streams |
| A quicker start | the journeys `j_just_answered`, `j_quit_paused_then_another` |
| Silences | `test_http.c`: a port that refuses, a PC that says nothing; the journeys `j_no_wifi`, `j_sunshine_stopped`, `j_open_game_in_the_way` |
| Triangle, buttons, dead zone | `test_input.c` (fails on the code of rc.4), `test_buttons.c` |
| The sound | `test_sound_out.c`: 400,000 values, each the same as the library's; the louder sound over its limit for 1 ms at most |
| Letters and stars | `test_text_batch.c`: the same rectangles, in the same places |
| The test of an option | `test_option_test.c`; three journeys of ten minutes, one with a pause |
| Direct display | `test_scan_out.c`: the screen, the chip and the decoder played on one clock for an hour, with up to 12 ms of jitter: the decoder never writes in what the screen reads |
| Going back to rc.4 | the code of rc.4 reading the settings, the sessions and the options of games written by this one |
| Every screen | three languages, two sizes of text, two layouts; 66 journeys |

### What is not known

- **Whether the direct display tears.** The rule that prevents it is checked against a model of the screen, not against the
  screen. The same idea runs in GreenVita, which shows its pictures at once and accepts the tear; here the picture waits for
  the refresh.
- Whether the decoder takes a time to wait where every homebrew gives it a zero ([hardware.md](hardware.md#the-video-decoder)).
  If it does not, the option turns itself off after 240 pictures, and the log says so.
- How much *Tasks at rest* saves: a third of the processor's work is an estimate from one task out of five.
- The direction of the accelerometer, never compared on a Vita.
