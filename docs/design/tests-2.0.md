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
