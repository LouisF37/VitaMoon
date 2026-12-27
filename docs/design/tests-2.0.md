# Tests of 2.0

What to look at in each beta of 2.0, and where to read it. Filled in as the results come.

## 2.0.0-beta.1: the engine

Everything here was checked on a PC only. On the Vita:

| What | How | Where to read it |
|---|---|---|
| Lighter frames | one session of Final Fantasy IX with the Smooth display, as those of 1.7.0-beta.4 | log line `edge smoothing (4x)`; column `render_avg_us` (4.7 ms before); the summary's `r2p` (41 ms before) and new frames a second |
| The menus and the quick menu | open the quick menu over a game: its edges stay smooth, the game under it looks the same | by eye |
| Restart the connection | quick menu during a game | the game comes back where it was; log lines `restart the connection`, `started in N ms` |
| Keep going after a loss | off, on, off, when the Wi-Fi loses frames; away from home if possible | by eye: a damaged picture rather than a frozen one; log lines `Going on without the lost frame`, `decode error`, `stall` |
| A full picture asked for again | nothing to do | log line `No key frame N ms after asking for it: asking again` |
| The pairing key | (encrypted then; no longer since rc.2, below) | |
| Waking the PC | from the home screen, the PC asleep | log line `signal sent N more times` |

The settings of the engine that the tests of 1.7 settled have not changed ([tests-1.7.md](tests-1.7.md)).
**Keep going after a loss** is the only new choice: it stays off unless a session shows it is better.

What is not known: whether the Vita's decoder accepts a frame whose reference is missing. If it answers with
an error, VitaMoon asks for a full picture and waits for it, as without the option, and the option will go.

## 2.0.0-beta.2: the interface

It holds what beta.1 changed as well: one install is enough to try both. Checked on a PC: every screen in three
languages and five themes, 39 journeys, memory checks. On the Vita, in this order:

| What | How | Where to read it |
|---|---|---|
| The start | open VitaMoon after the update | the PC is still paired, the settings and the favourites are there, the last sessions are in *Sessions*; log lines `start-up: ...` |
| The menus are smooth | move through the five sections, open and close the sheets | by eye; tell which screen drags |
| By touch only | go from *Games* to a setting and back without a button | by eye: a touch that does nothing, or the wrong thing |
| The start of a game | start one with the PC on, then one with the PC asleep | the four steps; how long the wake-up takes (log `signal sent N more times`) |
| Cancelling | ○ during the second and the third step | back to *Games* at once, and the next start works |
| Three fingers | during a game, three fingers on the screen, then again while the game uses the touch screen | the menu opens when wanted, and never by itself |
| A finger keeps its zone | hold L2 on the rear pad and let the finger slide | the button holds until it is lifted |
| The rating | after each session, before opening *Sessions*, say what it was worth | the rating should agree; if not, the date of the session and what was felt |
| The connection test | options of the PC, at home then away | its verdict against the next session; `connection.txt` in the PC's folder |
| Away | with the Vita on another network (a phone's) | *Games* offers *Play away*, and *Play at home* on the return |
| The notice of a new version | nothing to do | log line `last version published`, or `GitHub not asked`, with the reason |

What is not known: how long a page takes to draw on the console (the longest one uses 11 % of the memory for
shapes on a PC), whether the Vita's own list of certificates still accepts GitHub's, and whether three fingers
suit games that use the touch screen a lot.

## 2.0.0-rc.1: what was missing

Published on 25 December 2026, with everything of beta.1 and beta.2 in it: the version to try on the Vita. Nothing of
it has run on one yet.

What a study of the hardware adds to look at in the first session: `budget_avg_us`, the reserve of the Smooth display
(9.2 ms in 1.7, see [hardware.md](hardware.md#the-reserve-of-the-smooth-display)).

**Corrected**

- **No waiting for a PC left at home.** A PC that does not answer is woken up and waited for, up to a minute and a
  quarter. Away from home that wait was for nothing: when the Vita is on another network than the PC, VitaMoon now
  says at once that it does not answer, with *I am away* to try over the Internet. In beta.2, ○ ends the wait, and
  *Settings > General > Connection* switches to *Away*.
- The journeys that wake a PC up did not wait for it (their clock started one step too far): they do, and pass.
- The statistics file said the usual bitrate for a game that has its own.

**The start of a game.** 65 starts recorded from 1.6.0-beta.3 to 1.7.0-beta.4: 8.4 s from the press to the first picture
(median; 5.7 to 10.8 for eight out of ten). The answer of the PC takes 2.9 s, the seven exchanges that prepare the
stream 4.6 s, the rest 0.8 s.

- One of those exchanges takes from 15 ms to 2.8 s, 0.5 s in the middle, the same for a game launched and for one gone
  back into: neither the size of the answers nor the work of the PC explains it. VitaMoon read each answer until the PC
  closed the connection, although Sunshine says how long the answer is and closes right after it. It now stops at the
  end of the answer. **What that saves is not known**: the log now gives, for each exchange, the time to connect, to be
  answered and to read (`RTSP SETUP: connected in ...`), which will tell where the time goes.
- The statistics files are opened, and old ones deleted, once the stream runs: 0.6 s less before the first picture
  (measured in the log of 22 December: 0.31 s for each).

**The opening of the app.** 2.7 s until the games show, in those logs. The icon font held 4365 characters for 14 used
(864 KB read at each start, 0.22 s); half of the characters drawn ahead are now drawn after the menus show (about 0.2 s);
the mark goes to its place in 0.43 s instead of 0.64. **Expected: about 2 s**, to be read in the `start-up:` line.

**New**

| | Where | Checked on a PC | To check on the Vita |
|---|---|---|---|
| Text size, *Large* or *Normal* | Settings > Look | every screen, three languages, both sizes | which one reads best; that it changes at once |
| Transitions, menu sounds | Settings > Look | frame by frame; the sounds, as files | that no movement stutters; the volume; nothing during a game |
| A game can be hidden | △ on a game; PC, △ | screens, a journey | |
| □ lowers the bitrate after a bad session | Sessions | screens, a journey, the rules | that the next session is better |
| Report on a phone | Sessions, △ | real connections; 104 real logs and session files cleaned, nothing private left | the page opens on the phone; the file arrives whole |
| Update from the app | Help > About | a server that plays GitHub, well and badly; stopped at each step | **everything**: the certificate, the files put in place, the new start |

**The update can only be tried from the version that has it**: that one is installed with VitaShell; the next one, by
itself. To try it without waiting: install the version candidate, then publish the next one.

## 2.0.0-rc.2: the pairing left alone

Published on 25 December 2026, a few hours after rc.1, and to be tried in its place. A pairing can only be made again at
the PC, where a code is typed: for someone who plays over the Internet, losing it means not playing. Reading rc.1 again
with that in mind showed two ways to lose it:

- rc.1 encrypted the key at the first connection. This had only run on a PC, and 1.7 cannot read such a key: going back
  to it would have meant pairing again.
- When it could not read the pair, rc.1 made a new one in its place. Up to 1.7, VitaMoon never did.

What it was for, a memory card read by someone else, is a small risk next to that one. The encryption may come back later,
with the old key kept until the new one has been read back.

| | Checked on a PC | To check on the Vita |
|---|---|---|
| A pairing of 1.7 is read, its files not written | `test_identity.c`: same file, same date | the PC opens without asking for a code; no line about the key in the log |
| Going back to 1.7 | the pair made or left by 2.0 read the way 1.7 reads it; the settings 2.0 saved, read by the code of 1.7: the same values, but for the statistics on screen, which come back to off | 1.7.0-rc.1 installed over it opens the PC |
| A key encrypted by rc.1 | read, put in clear; cut in the middle; card that refuses the write | log line `key encrypted by an earlier 2.0: in clear again` |
| A pair that cannot be read | said on screen, files untouched, the PC not taken for one asleep (a journey) | |

## 2.0.0-rc.3: the code read again

The whole code of rc.2 was read again on 26 December 2026, before any return from a Vita. Four of the eleven defects were
shown on a PC first (the real `device.c` run with two PCs, two journeys, packages made for it), the others were read in the
code. Each correction that a PC can check has its test, which fails on the code of rc.2.

| | Checked on a PC | To check on the Vita |
|---|---|---|
| Forget this PC | `test_safe_file.c`: two PCs, the folder of the one shown and no other | with two PCs in the list only: the other one still opens |
| Files cut while they are written | `test_safe_file.c`: a cut at each step, a full card, with a rename that refuses to replace | settings, favourites and sessions are kept as usual; no file named `.new` stays in `ux0:data/vitamoon` |
| Going back to 1.7 | the real `device.c` and `config.c` of 1.7.0-rc.1 and of rc.3, one after the other on the same folder: the PC stays paired, with its two addresses, the connection in use and the settings the two have | 1.7.0-rc.1 installed over it opens the PC |
| Restart the connection, then *Try again* | journeys: fails then works, given up, lost while leaving | in a game, L + R + SELECT, *Restart the connection* |
| A display chosen in a game or during a pause | journeys: no question after the in-game menu; *Smooth* and *Lowest latency* follow each other in the same stream; the display of one game stays its own | the picture goes on after the pause; log line `display changed during the pause` |
| A PC added again, then given up | a journey: still paired | |
| A PC listed under another name | `test_safe_file.c`: known under the name it gives itself, kept in `device.ini` | log lines of the search at home |
| Updates refused wrongly | `test_update.c`: 28 files of very repetitive content, which rc.2 refuses | the first update made from the app |
| Corner shortcuts | `test_input.c`: a key and a button released when the menu or a pause opens | hold a corner, open the menu: nothing stays pressed on the PC |
| A pause while the connection is being lost | `test_connection.c` | turn the Wi-Fi of the PC off, then pause at once: "Connection lost" |
| The Vita refuses its keyboard | the message, rendered in three languages | the keyboard still opens everywhere text is typed: that one matters most |
| Longer waits over the Internet | `test_http.c` | an unreachable PC is said after about 8 seconds, no longer 3 |
| A game chosen while the games are being updated | `test_http.c`: the update gives way within a second | open VitaMoon, press × on a game at once |

What its first sessions on a Vita showed is in the [history](../HISTORY.md): the pairing, the report on a phone, a pause
and a session of 48 minutes went well. Against 1.7.0-rc.1: as smooth, the same delay on the Vita, a picture drawn in 3.7 ms
instead of 4.3 to 4.7, a game started about a second sooner. Two things did not: the sound (180 gaps in 48 minutes) and
the look of the screens.

Left for later, on purpose: checking the certificate of the PC at each connection. It touches the pairing, which can only be
made again at the PC.

## 2.0.0-rc.4: the sound, and the screens seen on a Vita

Published on 27 December 2026. The first photos of 2.0 on a Vita showed what the preview on a PC did not: vita2d draws no
line given to `vita2d_draw_array()`, so the outline of a card, of a switch, of the battery had never shown. The preview
drew them. It no longer does, and the outlines are now made of triangles.

| | Checked on a PC | To check on the Vita |
|---|---|---|
| Fewer gaps in the sound | `test_audio.c`; the packets of recorded sessions given to the code of rc.3 and of rc.4 | a session of half an hour: *Gaps in the sound* on its card, by ear every ten minutes; log lines `sound gap N`, columns `aud_underrun` and `aud_target_us` |
| The sound is not late | 80 ms at most by construction | a menu whose sounds follow the cursor |
| The screens | every screen, three languages, two sizes, five themes, 54 journeys | the outlines show; the lists and the card end at the same height; the sky shows behind the card |
| Text size, *Large* | nothing cut, three languages | every text changes at once, over the game too |
| The session card | `test_sessions.c`; the file read back by the code of rc.3 | the marks of the sound are where it was heard |
| A display that was *Paced* | read as *Smooth* | |

The setting of the text size has a new key (`larger_text`): the one of rc.1 to rc.3 was on by default and changed the small
texts only. The update therefore leaves the texts as they look today.
