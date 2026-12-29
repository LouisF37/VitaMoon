# Testing

Three levels: PC tests of the logic, a rendering of every screen on a PC, and measurements on a Vita.

## PC tests (`tools/tests`)

```sh
VITASDK=/usr/local/vitasdk tools/tests/run.sh
```

Built with AddressSanitizer and UBSan (any memory error or undefined behaviour fails the run), and run
by CI on every push.

| Test | What it checks |
|---|---|
| `test_audio.c` | the sound output (`src/audio/vita.c` itself, on a simulated clock and port) and its reserve (`reserve.h`): a steady network, waits of 40 to 70 ms every ten minutes, a cut, a pause, clocks 100 ppm apart; how many gaps are heard, how much is kept ahead, no click at a gap nor at a join |
| `test_latency.c` | the press-to-picture test (`src/video/latency_logic.h`) against a simulated PC page, capture, decoder and screen: every press measured, the warm-up presses left out, the parts adding up, the mean equal to the simulated delay; the test stops when the page is absent, never reacts or stays white, and releases A when stopped |
| `test_press.c` | the in-game delay meter's detector (`src/video/press_logic.h`) against simulated streams: a still menu answering each press 120 ms later (every press measured, to the frame, unambiguous), the quiet window filling first, answers nobody asked for, a frame already on its way, two presses for one answer, a press with no answer, a full queue, lost frames and key frames, one odd frame in the window, presses while the screen still moves; answers 450 ms after the press rejected (0.4 s limit); on a still screen, an answer 350 ms after the press doubtful (not measured, the press dropped) and one 183 ms after measured, a 350 ms answer on a busier screen measured (1.7); which samples count as reliable; the PC's reaction from the ping and the capture time |
| `test_netind.c` | the connection warning (`src/video/net_indicator_logic.h`): a poor connection in words for 3 s then the sign, kept 3 s after the end; no picture for more than 0.5 s, none before the first picture; a cause that gets worse said again, one that gets better or comes back shown as the sign only |
| `test_trace.c` | the frame trace (`src/video/frame_trace_logic.h`) against a simulated stream: one record per frame, the times relative to the trace's start (negative before it), a lost frame with no line, a key frame, a picture from the catch-up, a replaced one, two flips on one refresh (the first never seen), a writer three seconds behind that writes nothing twice, one that fell more than the ring behind, empty fields for steps that did not happen |
| `test_adaptive.c` | the late frames (`src/video/adaptive_logic.h`, CSV column `late_arr`): a frame late against the PC's capture times, a skipped frame, a frame number going back, a missing capture time and a pause not counted (the Adaptive Smooth test that used them until 1.7.0-beta.4 is gone, with its checks) |
| `test_config.c` | every setting survives a save and a load; old keys ignored (those of the decoder's former settings and tests not written again), out-of-range values reset; a display that is no longer offered becomes one that is; automatic bitrate, Home and Away (the Away one three quarters of the Home one, the stream starting with the one of the connection in use); a file that cannot be written is logged and the app goes on |
| `test_route.c` | the Home and Away connections (`src/route.c`): IPv4 addresses, private ranges, names; the home and Internet addresses of a PC changed one without the other, cleaned as typed (spaces, `:port`); the box's public address taken as the Internet address only when that one is empty or an IP (never a name typed by hand, never a private address); the state shown for each case at home and away, and which wins (at home before no Internet address; an answer at home before one over the Internet); a PC saved by 1.5 with its public IP in both addresses, back home |
| `test_sps.c` | the SPS rewrite sets the low-latency hints, stays within the room the renderer keeps, passes anything it cannot parse through unchanged |
| `test_misc.c` | URL encoding of the pairing name, percentiles of the session summary, the decisions of the automatic reconnection, PC names checked before they are used as folder names, a picture that stops (asked for, started again once), and pictures that come never taken for stopped, on the clock kept by the app (`src/video/picture_clock.h`, 200 games of 20 minutes), the battery said at 15 and 5 %, which statistics files are deleted (the last 100 streams are kept with their in-game presses file, nothing else in the folder is touched) |
| `test_quickmenu.c` | the in-game menu: what opens it (L + R + SELECT, three fingers put down together and held), moves in it, acts and closes it, with the buttons and with a finger (each row found where it is drawn), the measuring tools on their own page, when the game gets its buttons and the screen back |
| `test_loss.c` | what follows a lost frame, on moonlight-common-c's own file: the wait for a key frame, asked for once then every 500 ms, the frames let through with *Keep going after a loss*, and the cases where they are not |
| `test_identity.c` | the pairing key: made as 1.x made it, read again without a write, never replaced when it cannot be read (damaged, missing, another Vita's), a key encrypted by 2.0.0-beta.1 to rc.1 put back in clear, also when that is cut or cannot be done |
| `test_pair.c` | the whole pairing against the PC's side of it: right code, wrong code, given up, then paired |
| `test_log.c` | the log's ring (order, wrap-around, whole lines refused when full), its token buckets (burst, refill, report of the lines left out), the folding of repeated lines, and its files (`log_files.h`): one per run named after its start, the oldest deleted beyond 100 runs, nothing else in the folder touched |
| `test_ui.c` | which texts the title font can draw (Latin and its accents yes; Greek, Cyrillic, Japanese and malformed UTF-8 fall back to Inter), the picture of the waiting moon for each step and over the minute of reconnection, the interval between two pictures, every character of the translations among those rendered at start-up (`src/gui/prewarm.h`) |
| `test_splash.c` | the start-up screen's timeline (`src/gui/splash_logic.h`): the moon never goes back nor skips its phases after a long step, the mark comes only once everything is loaded, the move ends exactly on the top bar's mark and name (`theme.h`), and the name never covers the mark on the way, for names narrower and wider than "VitaMoon" |
| `test_library.c` | moments and order (`src/gui/library_logic.h`): "last played" (today, yesterday, days ago, dates across a new year and a clock set back), favourites first then the last played; the twinkle (`twinkle.h`): bounded, smooth from frame to frame, each star at its own moment; the moving sky (`orbit.h`, `stars.h`): four speeds, both directions, no jump on a change or after a stream, never over the moon, as much light as the still picture at every moment, no star popping in or out at the fastest speed; the touch pad's tap (`src/input/tap.h`): click, swipe, the tap time |
| `test_games.c` | the games the Vita remembers (`src/gui/games_logic.h`): the file of a PC written and read back (tabs and line breaks in names, Windows line ends, cut or foreign files, the file of 1.x), the order shown, the settings kept for one game |
| `test_sessions.c` | the sessions played (`src/sessions_logic.h`): a line written and read back, the cuts along the session, two streams of the same game joined when less than 3 minutes apart, the gaps in the sound and the moments they make, the rating, the sentence that goes with it, the time played over 30 days once the list is that old |
| `test_conn_test.c` | the connection test (`src/conn_test_logic.h`): what thirty round trips say at home and away, lost ones, no answer, the bitrate proposed |
| `test_rtsp.c` | the exchanges that start a stream, on moonlight-common-c's own file, against a PC that closes its connections late: each lasts as long as the answer, whole, cut in two, encrypted or not |
| `test_report.c` | the report of a session given to a phone: what is taken out of the files (addresses, names; and what must stay), which streams belong to a session, and `src/report.c` itself asked by real connections, idle ones and wrong addresses included |
| `test_update.c` | updating from the app: `src/update.c` and `src/vpk.c` themselves, with a folder in the place of the card and a server that plays GitHub: versions chosen, download cut, changed, too long, stopped, card full, package of something else; the files put in place, the system keeping one open, an interruption after each file; 28 files of very repetitive content; 400 damaged packages |
| `test_safe_file.c` | the files that must not be lost (`src/safe_file.c`) and the list of the PCs (`src/device.c`), with a rename that refuses to replace a file, as on the Vita: a write cut at each step, a card that is full; a PC forgotten and no other, a PC known under another name than its own |
| `test_input.c` | the controls (`src/input/vita.c`): a key or a button held through a corner of the screen is released on the PC when the menu or a pause opens; triangle sends triangle alone; the buttons chosen by the user |
| `test_connection.c` | the end of a stream (`src/connection.c`) while the player pauses or resumes: a loss stays a loss, and the stream is stopped once |
| `test_http.c` | the requests to the PC (`libgamestream/http.c`) against one that accepts and never answers: each thread gives up its own ones within a second or so, the time given to the connection is added to the whole |
| `test_sounds.c` | the sounds of the menus: silence at both ends, no click, never loud; with a folder as argument, writes them as `.wav` |
| `test_version.c` | which version is the later one (`src/version_logic.h`), betas and version candidates included |
| `test_touch_zones.c` | a finger keeps the zone it went down on until it is lifted (`src/input/touch_zones.h`) |
| `test_cover.c` | covers (`src/gui/cover_shape.c`): rounded corners with a smooth edge, and a picture of one colour told from a real cover |
| `test_waits.c` | the locks and waits of moonlight-common-c's threads (`Platform.c` itself) over an imitation of the kernel's: messages passed from thread to thread, none lost, none late |
| `test_video.c` | the display of the game and its statistics as they are (`src/video/vita.c`, `stream_stats.c`), in real time over a model of the console (screen, graphics chip, decoder, network): *Smooth*, a pause, pictures that stop, *Lowest latency*, the direct display, also refused by the screen or on a rough network, the decoder's signal, also unknown to the decoder. Nothing written in what is being read, no picture older than the one before, none taken for stopped; the session and `starts.csv` written. 20 s |
| `test_scan_out.c` | the direct display (`src/video/scan_out.h`): the screen, the graphics chip, the decoder and the display thread played on one clock for an hour; the decoder never writes in what the screen reads |
| `test_option_test.c` | the test of an option (`src/option_test_logic.h`): its course, a stream started again in the middle, the verdict against what changes by itself |
| `test_sound_out.c` | the end of the sound's decoding (`src/audio/sound_out.h`), its NEON code included through `neon_shim.h`: the library's own samples to the bit; the louder sound |
| `test_buttons.c` | the buttons chosen by the user (`src/input/buttons.h`) and the dead zone of the sticks |
| `test_text_batch.c` | letters and stars drawn together (`src/gui/text_batch.c`): the same rectangles as one by one |
| `test_wifi_rate.c` | the bitrate of each Wi-Fi (`src/wifi_rate_logic.h`) |
| `test_mdns.c` | the network search's mDNS reader (`third_party/mdnsniff`): a Sunshine answer is understood (name, address, port); a name pointing to itself, two names pointing to each other, every cut of an answer, a record longer than its packet and 20000 random or damaged packets neither hang nor crash it |

The run also checks that no file holds a real address, mail or device name (`tools/dev/private_check.py`), the
translations (`tools/i18n/check.py`), the history of the versions
(`tools/dev/history.py --check`) and the tool that makes the Releases pages, against an imitation of GitHub.

## Interface preview (`tools/ui-preview`)

```sh
VITASDK=/usr/local/vitasdk tools/ui-preview/run.sh /tmp/screens
```

`tools/ui-preview/screenshots.sh` makes the pictures of the README and of the guides the same way.

Compiles the real interface code against a fake vita2d drawing with cairo, plays scripted button
presses and writes every screen as a PNG in English, French and Spanish, in *Large* text (and in *Normal*, under
`normal/`, to see that it fits: `PREVIEW_TEXT=normal`), a few screens in each colour
theme (`themes/`), then lists any text that does not fit its box. Needs gcc and the cairo and freetype development packages.
`PREVIEW_SANITIZE=1` builds it with AddressSanitizer and UBSan, which then checks the menus for
memory errors and leaks as well.

The preview cannot download covers, so its games show their coloured tiles. `PREVIEW_COVERS=1` gives
five of them a downloaded cover instead, abstract pictures (two light, two dark, one bright) made in
`preview_main.c` and rounded by the same `cover_round_corners()` as the Vita's loader: `run.sh` renders
the Games and Sessions sections so in French (`covers/`), to check the selection frame on light and dark
covers.

The fake vita2d draws at once, while the Vita's GPU reads textures only after a frame is submitted.
It therefore checks two rules of the console and stops with a message when one is broken: no wait
for the GPU while a frame is open, and no texture freed before the GPU has finished every frame that
drew it. The theme change in the `settings_all` scenario covers the case that froze 1.0.0-beta.5.
It also counts what each frame takes from vita2d's vertex pool (1 MiB), with the sizes of vita2d's
own drawing calls: vita2d does not check that pool. More than half of it is reported, all of it
stops the preview; `PREVIEW_POOL_REPORT=1` prints the peak (11% in 2.0, the settings).

`games_states` shows the Games section in the state given by `PREVIEW_STATE` (`off`, `none`, `none_off`,
`version`, `away`, `away_only`, `at_home`, `no_pc`), and `settings_all` goes through every value of every
setting: nothing is written, but a text that does not fit is reported. `net_warning` shows the connection
warning over a stand-in for the game: in words (with the statistics line), the sign in the corner, and the
*Line* style. `update` goes through an update to its end, or to the one given by `PREVIEW_UPDATE` (`latest`,
`offline`, `damaged`, `stuck`).

The `splash` scenario plays the start-up screen (`src/gui/splash.c`) up to the first screen. Threads
run to their end as soon as they start here, so the steps of `main.c` take no time; each character
the start-up renders costs 0.5 ms of the virtual clock instead, about a Vita's pace. With
`PREVIEW_FRAMES=<folder>` every frame is written, numbered, to make a video of it:

```sh
PREVIEW_FRAMES=/tmp/frames /tmp/screens/preview splash fr /tmp/screens/fr
```

The `sky` scenario shows 12 s of the moving sky (Slow, clockwise;
`PREVIEW_SKY_SPEED=1..4`, `PREVIEW_SKY_ANTICLOCKWISE=1`). `PREVIEW_TIME_SCALE=<n>` makes time run
n times faster, to see the stars' path in a short video (twinkling is then turned off).

The `tour` scenario walks through the five sections at a human pace, for a film made the same way; `tour_next`
through what was new in 2.0.0-rc.1. `PREVIEW_SOUNDS=1` says at which frames the menus ask for a sound.

### Journeys

The screens alone do not show whether a press does what it should: Play started nothing until 1.0.0-beta.8,
and every screen looked right. `run.sh` therefore also replays **journeys** (`journeys.c`), from the first
screen to the end of a game, through the real menus, the real `src/connection.c` and the real libgamestream
(`client.c`, `xml.c`; only its pairing exchange is replaced). Under them:

- `fake_http.c` answers libgamestream's requests as Sunshine 2026.914 does (its `src/nvhttp.cpp`):
  `serverinfo` over HTTP, and over HTTPS only for a paired client; `applist`; `launch` refused while
  a game runs and `resume` refused when none does, both inside a normal answer as Sunshine sends
  them; `cancel`; and no `/unpair` (404);
- `fake_pc.c` stands in for moonlight-common-c: a stream starts only after an accepted launch or
  resume, through the stages and callbacks of `LiStartConnection`, on the calling thread;
- `preview_sys.c` keeps a virtual clock (frames and sleeps both move it) and stops a menu that
  sleeps 15 minutes without drawing anything: a hang.

A journey gives the buttons for each screen as it comes (sections, sheets, start, messages), what other
threads do meanwhile (in-game menu, stream lost, stream ended by the PC, game closed on the PC, PC waking up)
and what the Vita must ask the PC, in order. Any other request, screen or message fails it, as does a stream
left open. 54 journeys: the first launch, from the search of the PC to a game; play; pause, resume, quit;
quit and restart from the in-game menu; a start cancelled; stream lost and resumed, cancelled, given up, lost
three times quickly, lost while the game was closed; another game, accepted or declined, also from a paused
one; a game already open on the PC resumed or quit; settings changed during a pause, with and without the
restart; a bitrate chosen for one game; stream start failing, PC refusing, then working; PC ending the stream,
with and without the game; PC ending it or the Wi-Fi dropping during a pause; game closed on the PC while in the
menus; pairing again, cancelled, or refused because a request is still pending; PC not answering, asleep then
woken, asleep for good, the wait cancelled, no wait when the Vita is on another network; the Away connection offered and taken, played with its bitrate, a DynDNS name looked up
first, no Internet address known; a game hidden; the bitrate of a game lowered after a bad session; an update made, put off,
or refused while a game is paused; quitting VitaMoon with a game paused. The PC is opened at an address the log
shows (`open 192.168.1.24:47989`) and a stream's bitrate is logged (`bitrate 8000`), checked where a journey
expects it. Failures are written in `report.txt`; `PREVIEW_JOURNEY_LOG=1` prints every log:

```sh
tools/ui-preview/build.sh /tmp/p && /tmp/p/preview journeys en /tmp/p   # the list
PREVIEW_JOURNEY_LOG=1 /tmp/p/preview j_pause_resume_quit en /tmp/p
```

With `PREVIEW_SANITIZE=1` the journeys are also checked for leaks: the libgamestream leaks fixed in
beta.9 were found this way.

## Static analysis

Used for the November 2026 audit, not run by CI:

```sh
cppcheck --enable=warning,style,performance,portability --std=c11 -D__vita__ \
  -I src -I libgamestream -I third_party/moonlight-common-c/src src libgamestream
cmake -S . -B /tmp/analyze -DVITA_OPT_LEVEL="-O1 -fanalyzer" && cmake --build /tmp/analyze
```

## On a Vita

The streaming behaviour can only be measured on the console. Each stream writes
`ux0:data/vitamoon/stats/session-<date>.csv` (one line per second) and `.txt` (settings, Wi-Fi,
column legend, percentiles over the session). The checkpoint reports in [checkpoints/](checkpoints/)
hold the test plan and the results.

The press-to-picture test (quick menu, *Measure the delay*, with `tools/latency/latency.html` full
screen on the PC) writes `stats/latency-<date>.txt`: the delay of 20 presses from the moment VitaMoon
sends them to the moment the answer is on screen, and its parts. The options measured during the 1.1
betas, and what to read for each, are in [design/tests-1.1.md](design/tests-1.1.md).
