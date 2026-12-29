# Architecture

The app is C (gnu99), built with [VitaSDK](https://vitasdk.org). The interface is drawn with vita2d;
the streaming protocol is [moonlight-common-c](https://github.com/moonlight-stream/moonlight-common-c);
the requests to the PC (server info, pairing, game list, launch) are libgamestream, from Moonlight
Embedded.

## Source layout

| Folder | Content |
|---|---|
| `src/main.c` | start-up: data folder, log and settings, then the steps run behind the start-up screen (network, controls, decoder probe, PCs), then the menus |
| `src/log.c`, `src/log_core.c` | the log: levels, ring, writer thread, budgets (pure part tested on a PC) |
| `src/app_info.h` | name of the app and of its data folder (package identity: top of `CMakeLists.txt`) |
| `src/option_test.c`, `option_test_logic.h` | the test of an option during a game (off, on, off, a verdict), and what turns the options on trial off after a game that ended badly |
| `src/wifi_rate.c`, `wifi_rate_logic.h` | the Away bitrate of each Wi-Fi |
| `src/assets.c` | where the app's own files are read from |
| `src/config.c` | settings file `vitamoon.conf`: defaults, reading, sanitising, writing |
| `src/connection.c` | stream state machine (ready, paired, connected, paused) and moonlight-common-c callbacks |
| `src/video/vita.c` | video renderer: hardware H.264 decoding, frame slots, display thread, display modes |
| `src/video/latency_test.c`, `latency_logic.h` | press-to-picture test from the quick menu (state machine tested on a PC); test page in `tools/latency/` |
| `src/video/stream_stats.c` | per-second statistics, overlay, CSV and session summary; `histogram.h` for percentiles |
| `src/video/press_meter.c`, `press_logic.h` | in-game delay meter (detector tested on a PC) |
| `src/video/scan_out.h` | direct display: which pictures the screen may still be reading (tested on a PC) |
| `src/video/net_indicator_logic.h`, `src/gui/netwarn.c` | connection warning over the stream: what to show (tested on a PC), and its drawing |
| `src/video/frame_trace.c`, `frame_trace_logic.h` | frame trace from the quick menu: every step of each frame for 5 minutes (records and lines tested on a PC) |
| `src/audio/vita.c`, `reserve.h` | Opus decoding and audio output, classic and low-latency; how much sound is kept ahead (tested on a PC, the output itself included) |
| `src/input/` | controls: buttons, sticks, front and rear touch, motion, keyboard, shortcuts, mapping files; `touch_zones.h`: a finger keeps the zone it went down on until it is lifted (tested on a PC) |
| `src/power/vita.c` | clock boost while connecting and streaming, Wi-Fi and Bluetooth settings read from the registry |
| `src/thread_policy.c` | priorities and CPU cores of the streaming threads |
| `src/gui/` | the interface, [below](#the-interface) |
| `src/sessions.c`, `sessions_logic.h` | the sessions played: what is kept of each, how two streams of the same game are joined, the rating and the sentence that goes with it (tested on a PC) |
| `src/conn_test.c`, `conn_test_logic.h` | the connection test: thirty short connections to the PC, and what they say (tested on a PC) |
| `src/update.c`, `update_logic.h`, `version_logic.h` | new versions: asked to GitHub once a day, downloaded, checked and installed from *Help > About* ([below](#updating-from-the-app)); tested on a PC with a server that plays GitHub |
| `src/vpk.c` | reads a package and writes its files out, each checked |
| `src/report.c`, `report_logic.h` | the report of a session: its files without anything private, given to a phone by a small page ([below](#the-report-of-a-session)); tested on a PC by real connections |
| `src/i18n.c` | English, French and Spanish texts (checked by `tools/i18n/check.py`) |
| `src/device.c`, `src/check_host.c` | known PCs and their state (online, offline, address changed; away: online, unreachable, no Internet address, heard at home) |
| `src/safe_file.c` | the files that must not be lost: written next to their place, then renamed (the Vita does not rename over a file: the former one is removed just before, and a cut between the two is made good at the next reading); tested on a PC |
| `src/route.c`, `src/net_address.c` | the Home and Away connections: which address of a PC each uses, the two addresses kept apart (`route.c`, tested on a PC); names looked up with the Vita's resolver and the box's public address asked to a STUN server (`net_address.c`) |
| `src/wake_on_lan.c`, `wake_logic.h` | the signal that wakes the PC, sent again every second |
| `libgamestream/` | HTTP(S) requests to the PC, pairing (`gs_pair()` in `client.c`, its steps tested on a PC), the certificate and the key of each PC (`identity.c`), SPS rewrite (`sps.c`), URL encoding |
| `third_party/` | moonlight-common-c (vendored, patched), one file of libvita2d (patched), ENet, inih, h264bitstream, libuuid, mDNS sniffer, qrcodegen |
| `tools/` | PC tests, interface preview, translations, developer scripts, Sunshine helpers, LiveArea art |

## Threads and cores

The Vita gives applications three CPU cores. The streaming threads are placed as below
(dubleyu/vita-moonlight-relay's split; a setting until 2.0.0-beta.1). Priorities: smaller is more urgent; 64 is the highest for applications, 160 the default.

| Thread | Created by | Priority | Core | Role |
|---|---|---|---|---|
| main | system | default | any | menus; waits while a stream runs |
| `VideoRecv`, `AudioRecv` | moonlight-common-c | 64 | 1 | read the UDP sockets, FEC, reorder window |
| `ControlRecv`, `VideoPing`, `AudioPing` | moonlight-common-c | default | 1 | control channel and keep-alives |
| `VideoDec` | moonlight-common-c | 64 | 2 | hardware H.264 decode into a frame slot (`vita_submit_decode_unit`) |
| `AudioDec` | moonlight-common-c | 64 | 2 | Opus decode, classic output |
| `vita_audio_out` | audio/vita.c | 64 | 2 | low-latency audio output (5.33 ms blocks) |
| `vid_display` | video/vita.c | 64 | 0 | picks the frame and draws it (every display offered) |
| `vid_vblank` | video/vita.c | 64 | 0 | screen timing for *Lowest latency* |
| input (pthread) | input/vita.c | 96 | 0 | buttons, touch, sends controller events |
| `InputSend` | moonlight-common-c | default | 0 | sends input packets |
| motion, stats (pthreads) | input/motion.c, stream_stats.c | default | 0 | gyro/accelerometer, statistics once a second (and the lines of a frame trace) |
| `boxart` (pthread) | gui/boxart.c | 176 | any | cover art download, paused while streaming |
| `log_writer` | log.c | 191 | any | writes the log ring to the memory card, once a second or sooner |
| `startup` | gui/splash.c | default | any | at start-up only: the steps of `main.c` (network, controls, PCs) while the menu thread renders the fonts |
| `games` (pthread) | gui/games.c | default | any | reads the games of the PC in use from it, on its own copy of the list; stopped before the menu thread talks to a PC |
| `conn_test` (pthread) | conn_test.c | default | any | the connection test, about two seconds |
| `update` (pthread) | update.c | 180, then default | any | asks GitHub for the last version, 5 s after the start-up, once a day; from *Help > About*, asks, downloads or installs, one at a time |
| `report` (pthread) | report.c | default | any | while the QR code of a report is on screen: reads the files, then answers the phone |
| `ui_sound` | gui/sound.c | 96 | any | the sounds of the menus; ended before a stream, its output closed after 4 s of silence |
| `decoder_probe` | gui/settings.c | 191 | any | from the start-up: which stream sizes the decoder accepts; Settings and the start of a stream wait for its end |

moonlight-common-c calls `LiVitaThreadStarted()` (patch 0003) from each thread it starts, which sets
the priority and core by thread name (`src/thread_policy.c`). Threads that call into
moonlight-common-c or the HTTP client are pthreads: their locks are pthread ones, and
dubleyu/vita-moonlight-relay saw `sem_timedwait` crash in kernel threads.

## Stream states

`src/connection.c`: `DISCONNECTED → READY → PAIRED → CONNECTED ⇄ MINIMIZED (paused)`. A pause
(START + L + R) stops input, video and audio output but keeps the connection; the menus then own the
screen. The end of a stream can be reported by moonlight-common-c on its own thread (the PC quit the
game) while the menus end it too: `connection_connection_terminated()` is serialised by a lock so
that `LiStopConnection()` runs once. A pause and a resume take the same lock (2.0.0-rc.3): one asked for while the
stream is being lost is refused, and the loss leads to a reconnection.

Resuming checks whether a setting that only applies at stream start was changed during the pause
(resolution, bitrate, display mode, audio mode, reorder wait...) and offers to
restart the stream; the game keeps running on the PC.

A stream that ends while it runs with an error that means a lost link (time-outs, socket errors:
`reconnect_after_error()` in `src/reconnect.h`) is marked lost by `connection.c`. The menu thread, which
waits in `play_game()` (`src/gui/play.c`) while the stream runs, then shows "Connection lost", waits for the Wi-Fi
(`sceNetCtlInetGetState`) and starts the stream of the same game again every 3 s for a minute; the PC
resumes the game it kept running. An end by the PC or the user (`ML_ERROR_GRACEFUL_TERMINATION`), or a
problem on the PC that a new stream would meet again (capture, DRM, picture conversion), is not
reconnected, nor is a stream lost during the pause. Three streams in a row lost within 20 s of starting
stop the reconnection, and so does a game closed on the PC meanwhile (read with `gs_update_status()`
after a refused try).

What runs on the PC (`server.currentGame`) decides between *Play* and *Resume*, and between a
`launch` and a `resume` request. It is read from the PC with its games, each
time the Games section looks at it, once more just before a start, and recorded by `gs_start_app()` only once the PC has accepted the request: Sunshine
refuses inside a normal answer (status 400 or 503 in the XML), which libgamestream used to take for an
acceptance. A session that is only *ready* (a PC just opened) is marked *paired* by `play.c`
itself. These paths are replayed on a PC by the preview's journeys (`docs/TESTING.md`).

Threads that are not the stream's: the PC detection (`src/check_host.c`, `hostscan`) and
the network search (`src/gui/add_pc.c`, `search`) both read mDNS answers with
`third_party/mdnsniff`, so one runs at a time; each is stopped by a flag it checks at every step,
waited for and deleted. The detection reads the list of PCs under `devices_lock()`, which every change
of the list takes as well. It asks the network for the PCs (mDNS) before listening for each one: the
PCs answer each question once. With the Away connection it also tries each PC at its home address,
then at its Internet address (a name looked up once per scan); at home, a PC silent there is tried at
its Internet address too. At home it has the box's public address asked (STUN) at most every 10
minutes, in a short thread of its own (a slow name server must not hold the scan), kept under the
same lock; the menus' thread gives it to the PCs and saves them. The PS button is locked and unlocked only by the input thread.

The in-game quick menu (`src/gui/quickmenu.c`) lives inside the stream: the input thread calls
`quickmenu_handle_input()` with each sample before anything is sent to the PC, with what the fingers do on
the screen, which opens the menu on L + R + SELECT or on three fingers held together, moves in it and carries out the action (statistics, keyboard, `connection_minimize()`
for the pause; the quit is a request that the menu thread carries out once the stream is paused).
While the menu is open, and until every button and finger is lifted after it closed, the game receives nothing;
what it held is released once. The display thread draws the menu over each frame in `draw_and_flip()`,
from a copy of the state published by the input thread; Sunshine sends at least half the stream's frame
rate even on a still picture, so the menu is redrawn often enough. The decisions are in
`quickmenu_logic.h`, tested on a PC.

Colour themes: `src/gui/theme.c` holds five palettes (`k_themes`); `theme_select()` copies one into
`th_pal`, which the theme-dependent `TH_*` colours read, and loads its background
(`assets/bg_<theme>.png`, a lunar sky drawn by `tools/make_background.py`, one texture per frame like
any picture). Colours that carry a meaning (OK, warning, error, the PlayStation symbols) are the same
in every theme.

Stars of the background: `tools/make_background.py --stars` writes `src/gui/stars.h`, where the stars
of each picture are and, for the moving sky, a ring of stars around the moon (offset from its centre,
size, brightness and the height below which each one sets). With *Twinkling stars*, `theme.c` draws a
soft dot over each still star (`twinkle.h`: when and how much). With *Moving sky*, `theme_select()`
loads the picture without its stars (`assets/bg_<theme>_sky.png`) and `theme.c` draws the ring turned
by one angle, which `orbit_advance()` (`orbit.h`) moves on each frame from where it was, at the speed
and in the direction chosen: changing either does not make the stars jump, and the sky does not move
while no menu is drawn. Only the stars on the screen are drawn (about as many as the still picture
has); the horizon and the top bar are applied where each star is at the time. The dot is one 16 × 16
texture made at start-up.

Type: Inter for the text (Regular up to 16 px, Light above), Poppins, the logo's typeface, for the
titles (22 px and above). Each size has its own vita2d font instance, its glyphs prepared at start-up.

Start-up screen (`src/gui/splash.c`, timeline in `splash_logic.h`): `main.c` reads the settings, then
`splash_run()` brings vita2d up and draws the theme's sky and the moon from the first frame. The steps
of `main.c`, which draw nothing, run on the `startup` thread while the menu thread loads the fonts and
renders their characters a slice per frame (`theme_prewarm()`), so the two loads overlap and the moon
keeps moving. The moon waxes with the loading and becomes the mark (the last picture of
`assets/moon.png`, the same drawing as `logo_mark.png`) once both are done; the mark and the name then
move to where `theme_topbar()` draws them, the rest of the top bar fading in, and the first
screen fades in under it (`splash_take_intro()`). vita2d calls stay on the menu thread.
Poppins has Latin only: a title with a character it lacks is drawn with an Inter Light instance of the
same size, made the first time one is needed (`face_font()`, with the table
`src/gui/title_font_cover.h` and `text_cover.h`).

The waiting moon (`guilib_draw_moon()`, pictures in `assets/moon.png`, choice of picture in `moon.h`) fills
with the four steps of a start (`play.c`): PC found, game started, stream prepared, first picture. The stages
of `LiStartConnection` move the third step forward: they are drawn by `connection_set_stage_hook()` on the menu
thread before each stage's clock starts, at most one picture per 50 ms. The menus draw nothing after the last
stage, since from there the video thread may draw. The picture is freed before the game, so no texture of the
moon is kept during it. The names the quick menu draws over the game are prepared on the menu thread by
`quickmenu_set_context()` (`theme_prepare_text()`), so the display thread never rasterises glyphs or makes a
fallback font during play. A reconnection draws its own screen between tries, the moon filling over the minute
of tries; no picture is drawn during a try.

## The interface

Since 2.0 there is one screen: a menu on the left, always there, and the section chosen in it on the right.
Everything is made of the same parts, so that a change of one of them is a change everywhere.

| File (`src/gui/`) | Role |
|---|---|
| `theme.c` | colours, fonts, shapes, the sky, the top bar |
| `kit.c` | the parts of every screen: the grid (`K_*`), the white frame around what is selected, rows and lists, buttons, the side sheet, the message, the hints at the bottom; and the input, buttons and fingers |
| `say.c` | the same thing said the same way everywhere: a moment, a length, a bitrate, a rating |
| `shell.c` | the menu, the change of section, Quit. A section is a `section` of functions: `enter`, `tick`, `draw`, `act`, `hints` |
| `sec_games.c`, `games.c`, `games_logic.h` | **Games**: the large card and the grid; the PC in use, its games kept on the card and brought up to date in the background, the favourites, the options of each game, the covers in memory (32 at most) |
| `pcs.c`, `add_pc.c` | **PC**: how each PC answers, its options; finding, pairing, testing |
| `sec_sessions.c` | **Sessions** |
| `settings.c` | **Settings**: one table of rows in five tabs, the values of each, the two pages with a drawing (corners, edges of the rear pad); the sizes the decoder accepts |
| `sec_help.c` | **Help**: six topics |
| `play.c` | from a game chosen to the end of its stream: the four steps, the wake-up, the pause, the reconnection, the errors and what to do about each |
| `quickmenu.c`, `quickmenu_logic.h` | the in-game menu |
| `buttons_sheet.c`, `gamesay.c`, `text_batch.c` | the buttons of all the games or of one; a line said over the game; letters and stars drawn together |
| `netwarn.c`, `boxart.c`, `cover_shape.c`, `splash.c`, `guilib.c` | connection warning, covers from the PC, their corners and the empty ones, start-up screen, frames and buttons |

**Two layouts** (*Settings > Look > Layout*, `menu_layout`). *Classic* has its menu on the left; *Plain* has the sections as
tabs, turned by L and R from everywhere. The sections are written once: the grid of `kit.h` (`K_X`, `K_LIST_W`, `K_CARD_X`...),
`kit_row()` and `kit_card()` know which one is in use. Only the shell (`draw_top_tabs()`, `act_plain()`), the covers
(`draw_plain()`) and the tabs of the settings, turned by the arrows there, have code of their own. One of the two goes before
the final version.

**Fewer orders to the graphics chip**: the letters of a text are caught at the library's own function (`--wrap`, in
`CMakeLists.txt`) and drawn together, and the stars by brightness, 32 levels (`text_batch.c`).

The rules every screen follows, which `kit.c` holds rather than each screen:

- the arrows only move, ✕ opens, ○ goes back, △ gives the options of what is selected, L and R change tab,
  □ is used on one screen only (test again) and never on a game;
- what is selected has one white frame. The theme's colour means the main action or the value in use,
  nothing else; red is what closes or removes;
- whatever can be selected is also a zone to touch (`kit_zone()`, declared as it is drawn), the hints included:
  a touch selects, a second one opens; a menu entry, a tab or a button acts at once; a sliding finger scrolls;
- a choice opens a sheet on the right, with a sentence for each value and *Recommended* on the one the tests
  chose; a question or an error is a message in the middle, which says what to do;
- the large moon of the sky stays clear of the texts.

A page is drawn by a function; a sheet and a message are loops of their own, which draw the page dimmed behind
them. Everything runs on the menu thread. `games_update_stop()` comes before any request of that thread to a
PC: the HTTP client is shared.

## Updating from the app

*Help > About* asks GitHub for its last version (`/releases/latest`, or the last eight when betas count), and
shows what it brings: the page of each version carries that text in the three languages, in comments that
`tools/dev/release_pages.py` writes. Then, in order (`src/update.c`):

1. **Download** to `update/VitaMoon-<version>.vpk`. The connection is encrypted and the certificate checked
   against `assets/roots.pem`, the authorities that sign GitHub's sites (`tools/dev/make_roots.py`), else against
   the Vita's own list; never without a check. The file must have the size and the SHA-256 GitHub gives, be a
   whole package, and be VitaMoon's.
2. **The app lets go of its folder**: `sceAppMgrUmount("app0:")`. A running app keeps its own files open, and the
   system refuses to replace them (up to 2.0.0-rc.4 this step was missing). What the screens still need is then read from
   `ux0:app/VMOON0001/assets` (`src/assets.c`). The room left is asked of the card itself (`sceIoDevctl`, `0x3001`); a room
   that cannot be read stops nothing.
3. **Unpack** each file next to the one in use, as `<name>.new` in `ux0:app/VMOON0001`, checked against its sum.
   Until here nothing has changed: any failure deletes them.
4. `update/state.txt` says *ready*. Each file **takes the place** of the old one, which goes to `update/before/`, `eboot.bin`
   last, and is read again there. Then *done*.
5. **`sceAppMgrLoadExec`** starts the new program.
6. The next start (`update_settle()`, before the first picture) goes on where it was cut. `state.txt` says *tried*, then
   *again*, at each start of the new version until its first screen is there (`update_confirm()`): after two starts without
   one, or an unpacking that cannot end, the files of `update/before/` come **back**, and VitaMoon says so.

VitaDB Downloader updates itself the same way (its files written over, then `sceAppMgrLoadExec`); VitaShell
installs a small app that installs the new version and is then deleted. The first needs no second bubble. Its
limit: the Vita keeps its own copy of the LiveArea page and of the version it shows in the information of the
bubble, made when a package is installed; so the page has no version number.

## The report of a session

*Sessions*, △, *Report on a phone*. `src/report.c` reads the statistics files of the session's streams, whose
`.txt` ends with the log, and answers on the Vita's Wi-Fi address, port 8080 or one of the next seven, under a
path of six letters drawn at random; the page is closed with the screen. Before anything leaves the Vita,
`report_clean()` replaces every IPv4 and IPv6 address, network card address, `.local` name, PC name and Internet
name typed by the user with a word: `[address 1]`, `[PC 1]`. The same value always gets the same word, so that a
report can still be read.

## Data on the memory card

The data folder is the first that can be created among `ux0:data/vitamoon`, `ux0:vitamoon` and
`uma0:data/vitamoon` (`src/check_dir.c`; the name comes from `src/app_info.h`). On the first start
after the rename, Lune's folder (`ux0:data/lune`, or `ux0:lune`, `uma0:data/lune`) is moved to it, with
`lune.conf` and the logs renamed, so the pairing key and the settings carry over; the folder found
wins over the `key_dir` line of the settings file. It is not shared with
Moonlight, which keeps `ux0:data/moonlight`.

| Path | Content |
|---|---|
| `vitamoon.conf` | settings (`src/config.c`); unknown keys are ignored, out-of-range values reset |
| `<PC name>/` | per PC: client certificate and key (`client.pem`, `key.pem`), unique ID, `device.ini` (addresses, MAC, paired; `host`, the name the PC gives itself, by which it is heard at home when it is listed under another one). The key is in clear, as in 1.x: 2.0.0-beta.1 to rc.1 encrypted it, which kept 1.7 from reading it. Files that are there are never replaced, even when they cannot be read (`GS_BAD_KEY`): a pairing can only be made again at the PC |
| `<PC name>/games.txt` | its games as last read from it, shown before it answers (2.0; `home.txt` of 1.x is read once) |
| `<PC name>/connection.txt` | its last connection test |
| `sessions.txt` | the last 200 sessions, one line each: when, how long, the figures, the cuts along the session (`src/sessions_logic.h`) |
| `game_options.txt` | the display, the bitrate and the buttons chosen for one game only |
| `wifi.txt` | the Away bitrate of each Wi-Fi, by a number made from its name; the name itself is not kept |
| `trial.txt` | while a stream runs its first minute with an option on trial: found at the next start, it turns them off |
| `hidden.txt` | the games left out of Games, one app id per line |
| `new_version.txt` | the day GitHub was last asked, and its answer |
| `update/` | only during an update: the package, `state.txt`, how far it went, and `before/`, the files of the version in use until then |
| `stats/session-<date>.csv`, `.txt` | per stream: one line per second, settings and percentiles; the last 100 streams kept (`src/video/stats_prune.h`) |
| `stats/session-<date>-presses.csv` | per stream with a press measured by the in-game delay meter: one line per press (`src/video/press_meter.c`) |
| `stats/starts.csv` | one line per start of a game: the time of each part, the delays that followed; in the report of a session too |
| `stats/last_<app>.txt` | written by 1.x: figures of the last session of each game, read once to fill the Sessions list |
| `favorites.txt` | the favourite games, one app id per line |
| `boxart/<PC>/<app>.cover` | cover art, resized (192 x 256 RGBA; its corners are made transparent when it is loaded, `src/gui/cover_shape.c`) |
| `logs/vitamoon-<date>.log` | the log of each run, named after its start; the last 100 kept (`src/log.c`, `src/log_files.h`) |

## Log

`src/log.c` writes one file per run, `logs/vitamoon-<YYYYMMDD-HHMMSS>.log` in the data folder (the
start of the run, as the statistics files are stamped), and deletes the oldest beyond 100 runs (30 up to 1.6.0-beta.2)
(`log_files.h`, which shares its choice with the statistics files' `stats_prune.h`). Up to
1.0.0-beta.11 it wrote `vitamoon.log` and kept `vitamoon.1.log` .. `vitamoon.4.log`; those are moved
into `logs/`, named after their last change, on the first start of 1.0.0. A line reads `14:03:27.512 I stream  started in 412 ms`: local
time (to match the PC's Sunshine log), level (E error, W warning, I information, D detail), subject.

- **Normal log** (always): start-up (version, firmware, model, free memory, battery, Wi-Fi), each PC
  contacted (Sunshine version, GPU, pairing, running game, codecs), each stream (settings, each start
  stage with its time, video, audio and controller set-up, how it ended and after how long),
  reconnections, pause and quick menu, errors, moonlight-common-c's own messages, and one *health* line
  per minute of play (frames, losses, bitrate, ping, PC, decode and display times, sound gaps, Wi-Fi).
  By design a start-up and a ten-minute game come to about a hundred lines (not yet measured on a Vita).
- **Detailed log** (*Settings > Advanced > Detailed log*): every debug line of the code and of the
  HTTP requests (their query, which holds the stream key, is never written).

Callers format the line under a lightweight lock and copy it into a 64 KiB ring (`log_core.c`); the
low-priority `log_writer` thread puts the ring on the card once a second, at once after an error, and
reopens the file if a sleep closed it. No stream thread waits for the memory card. Floods are bounded:
the same line repeated is written once and then counted; each kind of line has a token bucket (a burst,
then a few lines a second; moonlight-common-c's loss messages 3 a second), and the next line written
says how many were left out; a full ring drops whole lines and says so; a file stops at 4 MiB.

