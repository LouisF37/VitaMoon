# Changelog

All notable changes of this project. Versions follow [Semantic Versioning](https://semver.org);
milestones are named after the phases of the moon ([docs/RELEASING.md](docs/RELEASING.md)).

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
protocol: [docs/GUIDE-FR.md](docs/GUIDE-FR.md#essais-de-la-11-bêta).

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
named *Lune*; their detail is in [docs/history/betas.md](docs/history/betas.md).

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

## Before this project

The history of the Vita port up to 0.13.2 is in
[xyzz/vita-moonlight's changelog](https://github.com/xyzz/vita-moonlight/blob/vita/CHANGELOG.md).
