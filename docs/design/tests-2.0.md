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
| The pairing key | nothing to do: the PC stays paired | log line `key of an earlier version: now encrypted`, once per PC |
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

## Since 2.0.0-beta.2

Corrected in the code, for the next version:

- **No waiting for a PC left at home.** A PC that does not answer is woken up and waited for, up to a minute and a
  quarter. Away from home that wait was for nothing: when the Vita is on another network than the PC, VitaMoon now
  says at once that it does not answer, with *I am away* to try over the Internet. In beta.2, ○ ends the wait, and
  *Settings > General > Connection* switches to *Away*.
- The journeys that wake a PC up did not wait for it (their clock started one step too far): they do, and pass.
