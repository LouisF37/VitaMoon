# Tests of 1.7

What the three weeks of tests of 1.6 decided (23 November to 11 December 2026, Final Fantasy IX at 60
frames a second, 960 x 544, at home on the Vita's 2.4 GHz Wi-Fi and over the Internet), and the three
options of 1.7.0-beta.1 that try to lower the delay left. The figures come from the `stats` files, the
logs and the frame traces of those sessions, gathered in the test workbook.

## What 1.6 decided

| Setting | Decision in 1.7 | Measured |
|---|---|---|
| Profile and display | *At home* (Smooth display, every option on) stays the default; *Lowest latency* stays offered (renamed back to *Smooth* in beta.2) | Smooth costs one frame: 88 ms on the Vita side against 70, 166 ms on the test page against 149, 183 ms in game against 166. It removes the stutter: 57 new frames seen a second against 46 to 51 in Low latency, where 16 to 22 % of the refreshes repeat a frame. Louis rated Smooth 4/5 and Low latency 3.5/5, and did not feel the 10 ms between them that day |
| Paced display | kept, for uneven arrivals (away) | at home, 88 ms on the Vita side (Smooth 86), 55.3 new frames a second, its margin between 0 and 33 ms |
| Resolution | 960 x 544 by default | against 1280 x 720: one frame less (150 ms against 166 on the test page, 82 against 102 ms on the Vita side), a third of the lost frames (3.4 a minute against 10.5) and half the sound gaps |
| Bitrate | Auto (8 Mbps at 960 x 544) | 10 Mbps: nothing visible, almost three times more sound gaps |
| Maximum CPU and GPU speed | off (since 1.6.0-beta.4) | decoding 2.7 ms against 3.2, nothing visible, more battery |
| Longer frame queue (T6) | always on: `LiVitaDecodeQueueSize()` returns 60 | the queue of 60 absorbed the aftershocks of 0.3 to 0.7 s of a Wi-Fi freeze (24 to 28 frames waiting, no overflow); one overflow only, after a freeze of 1.36 s |
| Skip late frames | removed (option, `late_frames.h`, its PC test) | not tried in the end: with the queue of 60, the display already drops the extra frames after a freeze and the delay is back to normal within a second. The CSV keeps its `late_hidden` column, always 0 |
| Show frames at once | moved to *Advanced*, off | about 9 ms sooner, with frames torn in two that Louis found bothersome |
| Stronger catch-up (T5) | kept in *Tests (beta)* | not measured yet |

The settings help now states these figures for the value chosen (`row_help_now()` in
`src/gui/ui_settings.c`), with *Recommended* for the values above and the line in orange for the values
found worse.

## Why the decoder keeps frames

In game the hardware decoder still holds about 3 pictures (2.1 to 2.7 on the test page), about 16.5 ms
each, on top of a picture being decoded. The traces of 7 and 10 December (53,505 decoder calls) show
where they come from:

- each call returns at most one picture; a call that returns none leaves one more inside, until the
  catch-up gets it out;
- a call started less than 8 ms after the previous one returned nothing 7 to 10 % of the time; 9 ms or
  more after, 0 to 1 %. These close calls were 9.8 % of the calls and 87 % of the empty answers;
- second by second, the pictures held follow the network's jitter (correlation 0.18 to 0.29), not the
  size of the frames (0.03 to 0.05): 2.54 on another Wi-Fi network (jitter 1.95 ms, 9.7 empty answers a
  minute), 2.93 to 3.17 at home (jitter 3.6 to 4.8 ms, 15.5 to 16.4 a minute) at the same frame size.

Frames bunched by the Wi-Fi reach the decoder too close together, and the decoder, still busy, answers
none. What other clients do:

- **VitaRPS5** (issue #413, closed 20 October 2026): the same catch-up as VitaMoon (where the idea
  came from). Spacing the calls is listed there as option 3, never tried ("not yet measured").
  Resetting the decoder at a key frame costs a freeze of 0.4 to 1.5 s; the mode 0x80 had no effect;
  at 720p the decoder kept about one picture more than at 540p.
- **Vita Moonlight 1.0.0** (xyzz, 17 November 2026): one call per frame, no catch-up; the frames
  waiting before the decoder are dropped from 4 on; a new 848 x 480 mode. Its legacy video code is
  that of 0.13.2, formatting apart.
- **FFmpeg for the Vita** (AorsiniYT, `libavcodec/vitadec_video.c` at d395e7a, used by Vita
  Moonlight's FFmpeg path): `vita_h264_low_delay_mode=low` calls
  `sceAvcdecSetLowDelayModeNongameapp(..., 0)`, the "Low" that VitaMoon measured in 1.6 (no effect at
  960 x 544). With `AV_CODEC_FLAG_LOW_DELAY` the access units go to the decoder with empty timestamps
  (pts and dts 0xFFFFFFFF); Vita Moonlight's comment says that without the flag *h264_vita retains 1
  extra frame*. VitaMoon has set the pts to the frame number since 14 November (commit f871597): every
  hold measured since was with a pts.
- None of the clients read (VitaRPS5, Vita Moonlight 1.0.0, vita-moonlight-relay, vitaki-fork,
  OpenNOW-vita) spaces its decoder calls.

## The options of 1.7.0-beta.1 (*Settings > Tests (beta)*, off by default)

| Option | What it changes | Where to look |
|---|---|---|
| Stronger catch-up | as in 1.6.0-beta.4 | CSV `pull_retry`, `pull_retry_got`, `hold_avg_x100` |
| Frames without timestamps | the access units carry an empty pts, as FFmpeg's with `AV_CODEC_FLAG_LOW_DELAY` | CSV `hold_avg_x100`; log line `picture order` absent; the delay on the Vita side |
| Spaced decoder calls | a frame is fed at least 10 ms after the start of the previous feed, unless 3 frames or more wait; the wait is at most 10 ms | log lines `decoder calls` and `spaced decoder calls`; CSV `hold_avg_x100`; the delay on the Vita side |
| Stream in 848 x 480 | the PC is asked for 848 x 480 (same bitrate); decoded at that size into a texture of that size, which the GPU stretches to the screen | log `stream stretched to the screen`; CSV `hold_avg_x100`; sharpness |

Each is tried A-B-A, 10 minutes a round, in Smooth on FF9, at the same place.

**Which frame a picture is.** The decoder copies the pts of an access unit into the picture it hands
back; VitaMoon reads it to know which frame is shown (delay meter, frame trace). Without timestamps the
frame is taken from the feeding order instead: the decoder hands pictures back in the order it was fed
(no B-frames), so the n-th picture out is the n-th frame in (`fed_ring`, `handed_frame()` in
`src/video/vita.c`). With timestamps, every picture compares the two and the end of a stream logs
`picture order: N of M pictures out of feeding order`: 0 means the order can stand for the pts.

**Gaps.** Every stream, test or not, ends with `decoder calls: A less than 8 ms after the previous one
(B without a picture), C later (D without a picture)`. With *Spaced decoder calls* on, A should fall
near 0, and the question is whether the pictures held (`hold_avg_x100`) fall with it, against the up to
10 ms each spaced frame waits. The gain hoped for is 10 to 15 ms on the Vita side, if the close calls
are the cause.

**848 x 480.** The 1.6 tests at 1280 x 720 held about one picture more than at 960 x 544, as VitaRPS5
saw between 720p and 540p; 848 x 480 checks whether a smaller picture holds fewer. The decoder writes
848 x 480 at its own size (`update_scaling_settings()`), and `draw_streaming()` stretches it by 1.132
and 1.133; the picture is a little softer. The automatic bitrate stays the one of 960 x 544 (8 Mbps):
only the copy of the stream settings sent to the PC changes (`start_stream()` in
`src/gui/ui_connect.c`). If the Vita's decoder refused that size, the stream would fail to start with
the decoder's error in the log.

## Other changes of 1.7.0-beta.1 measured on the next sessions

- **Settings open at once.** Opening Settings stopped the PC scan first, which waited up to 2 s for a
  blocking connection (`The scan did not end within 2 s` on 10 December, the scan itself ending 8 s
  later). The scan now goes on while Settings is open; anywhere else it stops within about 100 ms
  (non-blocking connections looked at every 100 ms, name lookups aborted), and the log says how long
  (`scan stopped in N ms`).
- **Menu frame times.** Each page logs `menu: <page>: first frame after N ms, then F frames in T ms
  (R a second), worst W ms, S over 20 ms; drawing A ms on average, M at most`. The first frame counts
  from the last frame of the page before: it is the freeze a page change shows.
- **Quick menu in Smooth.** Drawn over the game, the quick menu took 12 ms a frame instead of 6: the
  Smooth display missed every refresh (30 frames a second) and raised its margin for minutes after.
  While it is open the frame is drawn 15 ms before the refresh and its cost is not learnt; the
  statistics line is not drawn under it.
- **In-game delay meter.** In the FF9 sessions of 1.6, 5 answers took 224 to 313 ms to their first
  packet, all on a still screen of about 1 KB: other movements, where the right answers took 65 to
  120 ms. An answer more than 200 ms after its press on a screen whose reference is under 2 KB is now
  counted as doubtful and not measured (`press_logic.h`; `doubtful answers` in the session summary).
- **Connection warning** (*General > Connection warning*): the blinking icon of a poor connection is
  replaced by the cause in words at the top for 3 s, then a small sign in the corner, kept 3 s after
  the end; orange for a poor connection (moonlight-common-c's `CONN_STATUS_POOR`), red when no new
  picture came for 0.5 s. A frozen picture is drawn again when the warning changes, so that it shows
  during the freeze (`net_indicator_logic.h`, `src/gui/netwarn.c`; the *Line* style draws a bar at the
  top instead, *No warning* nothing).
- **Quick menu > Display** switches between Smooth and Low latency during the stream, marked in the
  statistics (`stream_stats_mark`) and in the log (`display switched from the quick menu`).

## What the tests of 1.7.0-beta.1 decided (11 and 12 December 2026)

FF9 at 60 frames a second, 960 x 544, at home, A-B-A rounds of 5 to 15 minutes. The Vita side is the
median of `r2p` (first packet to the refresh that shows the frame); held pictures are `hold_avg_x100`.

| Test | Result | Decision in beta.2 |
|---|---|---|
| T8, frames without timestamps | pictures held 3.17 / 3.23 / 3.42 (off / on / off), Vita side 89 / 90 / 97 ms: no effect | removed |
| T9, spaced decoder calls, Smooth | held 3.03 → 2.09 and 3.37 → 2.20; Vita side 83 → 65.5 and 93.5 → 75 ms; as smooth (56 to 58 new frames a second); same battery (0.26 % a minute) | on by default, moved to *Advanced* |
| T9, Lowest latency | held 3.20 → 2.17 and 3.41 → 2.14; Vita side 72 → 56.5 and 75.5 → 55.5 ms | same |
| T9, check | off again on 12 December: 3.23 held, 89 ms (72 ms the round before, on); 70 minutes of play in Lowest latency that evening: 56 ms all along, 2.1 held | |
| T10, 848 x 480 | held 2.14 / 2.01 / 2.18, Vita side 73.5 / 71 / 72 ms, decoding 3.05 / 2.55 / 3.05 ms; a softer picture | removed, with the stretching code |

With the spacing, calls less than 8 ms after the previous one fell from about 10 % of the calls to 0.1
to 0.9 %. The test page in Smooth gave 149 ms (1.6: 149 to 166 ms), its part from the first packet to the
decoder's output 35 ms, the lowest seen in Smooth.

**Spaced decoder calls as a setting.** `config.decode_spacing` (key `decode_spacing`, *Advanced*). The
profiles set it: on for Smooth and Lowest latency, off for Paced, which was not measured with it; it is
not part of what makes a profile (`current_profile()`), so it can be turned on in Paced without the
profile becoming *Custom*. A settings file without the key (1.7.0-beta.1 or older, whose
`test_decode_spacing` is no longer read) takes the default of its display (`config_file_parse()`).

## The option of 1.7.0-beta.2: Two-step decoder (T12)

The decoder still holds about 2 pictures (33 ms, half of the Vita side in Smooth). With the public call
(`sceAvcdecDecode`) a frame goes in and at most one picture comes out in the same call: a picture
finished between two arrivals waits for the next frame. Three projects set the decoder up through the
firmware's internal calls instead: OpenNOW-vita (GeForce NOW client, `src/streaming/video/decoder.rs`),
VitaIPTV (`src/tsplayer.c`, tested on a Vita above 720p) and FFmpeg-vita (`vitadec_video.c`, above
1280 x 720 only). VitaIPTV's notes: `sceVideodecSetConfigInternal(2)` and decode mode 0x80 make the
decoder "hand pictures out as they are ready", though "pictures come out one or two units later than
they went in". VitaRPS5 tried mode 0x80 alone (issue #413): no effect.

*Tests (beta) > Two-step decoder* (`config.test_two_step`, `two_step_open()` and the functions after it
in `src/video/vita.c`):

- **Set-up**: `sceVideodecSetConfigInternal(2)`, `sceAvcdecSetDecodeMode(0x80)`,
  `sceVideodecQueryMemSizeInternal()`; the codec memory in video memory (1 MiB aligned), opened for the
  codec engine (`sceCodecEngineOpenUnmapMemBlock`, an address 256 KiB aligned); the library with
  `sceVideodecInitLibraryWithUnmapMemInternal()`, its control structure in VitaIPTV's layout and, if
  refused, in OpenNOW-vita's (the two projects describe it differently); then
  `sceAvcdecQueryDecoderMemSizeInternal()` and `sceAvcdecCreateDecoderInternal()`, the frame memory as
  for the usual decoder. Any refusal undoes everything and the usual decoder is set up; the log names
  the step and its code. The low-delay mode is not set (VitaMoon measured it without effect in 1.6).
- **Decoding**: `sceAvcdecDecodeAuInternal()` feeds the frame, then
  `sceAvcdecDecodeGetPictureWithWorkPictureInternal()` takes a ready picture, if any, into the frame's
  texture; the read is asked again every 1 ms while the decoder holds pictures, until the next frame
  waits or 14 ms after the feed. A picture read later replaces the one already in the texture, as the
  catch-up does; the catch-up of the usual decoder is not used. "No room" (0x8062000A) takes a
  picture out and gives the frame again; "invalid" (0x8062000D) is counted, not an error (VitaIPTV saw it
  on frames that decoded fine).
- **Work picture probe** (removed in beta.3: nothing ever came out): every project passes an empty array
  for the second argument of the read. For the first 600 reads (about 10 s) VitaMoon gave it one
  picture, in a spare texture never shown, and logged the first 8 that came back and a summary.
- **Log**: `two-step decoder:` lines at the set-up and at the end of a stream (frames fed, pictures out
  at once, by a later read and how long after the feed, reads, frames without a picture), `work
  picture probe:` lines. The CSV's `pull_try` and `pull_got` count the later reads; the trace's `how`
  is 3 for a picture from a later read.
- The internal calls change a setting of the decoder for the rest of the app's run: VitaMoon is
  restarted before each round of the A-B-A.

The prototypes are VitaIPTV's; `libSceVideodec_stub` (SceVideodecUser) has the decoder's calls and
`libSceCodecEngine_stub` the codec engine's, as VitaIPTV links them.

## Other changes of 1.7.0-beta.2

- **Profiles**: *At home* is *Smooth* again; *At home* only names the connection.
- **Home screen covers**: each cover was read from the memory card one row at a time (256 reads), about
  0.1 s each, eight frames of 98 to 130 ms whenever the home came back after a stream. Now one read
  (`boxart_load_texture_from()`); the log gives the time (`covers: N loaded in T ms`). The `menu: home`
  line no longer counts a stream started from the home as one of its frames (`gui_perf_page(NULL)` in
  `start_stream()`).
- **Address in the logs**: the box's Internet address is cut (`route_address_for_log()`: a public IPv4
  keeps its first two numbers, a name its last two labels), in the STUN line, the Away connection and
  host lines and the detailed log of the saved PCs.
- **Settings help**: every description rewritten; Spaced decoder calls has its own, by display.

## What the tests of 1.7.0-beta.2 showed (12 and 13 December 2026)

Final Fantasy IX at 60 frames a second, 960 x 544, Smooth, spaced decoder calls on, at home; firmware
3.65 with HENkaku (its version spoof reads 3.74). The rows are in the test workbook (106 to 112).

- **T12, the set-up**: every step answered 0 on 3.65 (configuration, decode mode, 5632 KiB of codec
  memory, the library in VitaIPTV's layout, the decoder); no decode error in about 54 minutes with it.
  The work picture probe gave nothing in 600 reads, twice.
- **T12, the delay**: Vita side (first packet to screen) 36.8 and 36.6 ms on average with it, against
  75.7 and 70.8 ms without (A-B-C-D on 12/12, 8 to 19 minutes each): about 36 ms less. The decoder held
  0.2 to 0.3 pictures instead of 2.1.
- **T12, the cost**: 53.9 and 52.8 new frames seen a second instead of 58.3 and 58.5; 10 to 12 % of the
  refreshes with no new frame instead of 2.4 to 2.8 %. The end-of-stream count said why: 2937 of 30081
  frames still in the decoder when the next one arrived (9.8 %).
- **The frame trace of 13/12** (two traces of 5 minutes, 35 501 frames): a picture leaves the decoder
  10.7 ms after its feed (median; 9 in 10 between 8.8 and 11.7 ms, 99 % before 13 ms). In every case of
  a lost picture the next frame was already waiting; it went in 9.7 ms after the previous feed (the
  spacing), about 1 ms before that picture left, which then came out with the next feed and was
  overwritten by the next picture in the same texture (10 % and 14 % of the frames of the two traces).
  Waiting for it would delay the next picture by 1 to 2 ms on those frames only, 0.1 to 0.3 ms on
  average. The reads came every 1.9 ms on average with a 1 ms wait asked.
- **Where the 36 ms go** (trace medians): first packet to whole frame 1.7 ms, to the picture out of the
  decoder 13.5 ms, then 22 ms to the screen, 12.8 of them before the Smooth display picks the picture:
  28 % of the pictures wait one refresh more, behind another one. In the first two minutes, in menus at
  34 frames a second, the Vita side was 28 ms. A simulation of the Smooth display on the trace
  reproduces the wait (12.5 against 12.8 ms): always showing the newest frame would save about 5 ms
  and show 48.5 new frames a second instead of 53, which is what Low latency gives.
- **T12 with the Low latency display** (152 s switched from the quick menu, same session): 31.3 ms
  (p50 29 ms) against 38.0 ms in Smooth at the same time, 47.3 new frames a second, 21 % of the
  refreshes with no new frame.
- **Wi-Fi freezes**: with T12 the decoder takes in every frame that arrives at once after a freeze (up
  to 86 after one of 1.6 s), and the picture stays up to 0.6 s late for about 2 s; the usual decoder
  shows the same kind of tail (0.5 s after a freeze of 0.26 s), the frames waiting in
  moonlight-common-c's queue instead.
- **Home screen**: after a stream the worst frame is now 37 to 45 ms (98 to 130 ms before), as at the
  start of the app; a cover takes 24 to 33 ms to load, and the covers were read again at each return,
  even from Settings.
- **Switching the display from the quick menu** (end of U1): six switches, each applied in about 15 ms,
  no stall.
- Three rounds out of four were left by Pause and the app closed from the library: no end-of-session
  summary.

## Changes of 1.7.0-beta.3

- **Two-step decoder, the reads** (`two_step_poll()`, `two_step_poll_stop()`): the reads go on while
  the next frame waits, until this call has a picture or 13 ms after the feed (`TWO_STEP_POLL_MAX_US`,
  was 14); they stop early only when 3 frames wait (`TWO_STEP_QUEUE_STOP`, as the spacing) and the
  decoder holds fewer than 3. A picture read while no frame waits still replaces the one in the texture
  (the catch-up). The wait between reads is 0.5 ms (`TWO_STEP_POLL_US`, was 1); the log gives the real
  interval and how many reads went on while the next frame waited.
- **Two-step decoder, after a freeze**: the decoder is never given a frame while it holds 3
  (`TWO_STEP_MAX_AHEAD`): the reads wait for a picture first, and the frames that arrived together wait
  in moonlight-common-c's queue, where a later version can drop them.
- **Work picture probe** removed, with its texture.
- **Session summary at a pause** (`stream_stats_on_pause()`, called by `connection_minimize()`): the
  percentiles and the library's short summary are written when the stream is paused, then again at its
  end; the summary at the pause is headed as such.
- **Home screen covers** stay loaded while Settings or Help is open (`before_light_page()`), and the
  home keeps them when it comes back to the same PC's folder; any other screen still frees them.
- **Not done**: a Smooth display without its reserve. The simulation above says it would be Low
  latency under another name (about 5 ms less, 4.4 fewer frames a second); the two-step decoder's lost
  pictures also fed that reserve, so the Smooth display is measured again once they are gone.

## What the tests of 1.7.0-beta.3 showed (13 December 2026)

Final Fantasy IX at 60 frames a second, 960 x 544, at home; rows 113 to 117 of the test workbook.

- **Smooth, two-step decoder off / on / off** (09:39, 09:49, 10:06): Vita side 68 / 41 / 68 ms (p50),
  55.9 new frames a second with it against 56.8 without; 264 pictures lost of 54 415 with it (0.5 %,
  9.8 % in beta.2). The decoder never held more than 2 pictures (86 after a freeze in beta.2).
- **Lowest latency with it** (10:13): 28 ms on the Vita side (p50; 56 in beta.2's tests without it), 51
  new frames a second, 117 ms from a press to the picture in game (11 presses; 89 ms before the first
  packet).
- **Smoothness, on calm seconds only** (network steady, the game at 60): 58.3 / 58.0 / 55.5 new frames a
  second; seconds with 3 refreshes or more without a new frame 12 / 24 / 24 %. The round with the decoder
  sits between the two without: no measurable cost. But it drops a little more (0.9 decoded pictures a
  second never shown, against 0.4 to 0.6), and the usual decoder's 2 frames also absorbed late frames:
  with the same jitter (35 to 60 ms in a second), 85 % of such seconds had 3 repeats or more with it
  against 70 and 89 % without. Louis found it "sometimes a little less smooth".
- **Network**: the round with the decoder had more large gaps (7.5 % of the seconds with a frame 60 ms or
  more late, against 1 to 3 %), the lags of its first minutes.

## Changes of 1.7.0-beta.4

- **Two-step decoder** (`two_step_decoder`, Advanced, on by default but off for Paced, like
  `decode_spacing`; `test_two_step` is no longer read). The internal calls change a setting of the
  decoder for the rest of the app's run: the help asks for a restart after turning it off, and a stream
  that starts without it after it was used logs a warning.
- **Firmware without the internal calls**: `libSceVideodec_stub_weak` and `libSceCodecEngine_stub_weak`
  instead of the strong stubs. A weak import missing from the firmware keeps the stub vita-elf-create
  writes, `mvn r0, #0; bx lr` (checked in the built program); `two_step_calls_missing()` reads the 12
  stubs before any internal call and falls back to the usual decoder, naming the missing one. A refused
  configuration (`sceVideodecSetConfigInternal`) or decode mode now means the usual decoder too, and an
  address of `0xFFFFFFFF` from the codec engine is an error.
- **Adaptive Smooth** (T13, *Tests (beta)*, off; `adaptive_logic.h`, tested by `test_adaptive.c`). The
  Smooth display shows the oldest frame waiting and drops a lasting backlog: after 20 refreshes in a row
  with 2 frames or more waiting (`SMOOTH_BACKLOG_LIMIT`), one goes. A late frame leaves exactly that
  backlog behind it (the frames behind it arrive together), a reserve that absorbs the next late frame,
  and it used to be dropped a third of a second later. With the test, for `ADAPT_CALM_MS` (10 s) after a
  frame that came `ADAPT_LATE_US` (35 ms) or more later than the previous one, compared with the time
  between their captures on the PC (`pts_ring`), only a second frame waiting counts towards the backlog.
  Cost: one frame of delay while the reserve is there. A frame 40 ms late, which repeats two pictures,
  repeats one with the reserve; two would need a second reserve frame (33 ms), not tried. The trigger is
  the lateness of the frames only: refreshes without a new frame are not used, as the game's own skipped
  frames make them too (13 to 22 % of the seconds of 13/12 had one).
- **Quick menu > Adaptive Smooth (test)**: switched at once (`vitavideo_set_adaptive_smooth()`), marked
  in the statistics, saved; greyed out unless the display is Smooth. Ten rows, 33 px each (36 put the
  menu below the screen).
- **CSV**: `adapt_on` (Smooth refreshes with the reserve kept) and `late_arr` (late frames, every display)
  in place of `pull_retry` and `pull_retry_got`; the summary adds both. Log lines `adaptive smooth:`
  when the reserve starts being kept and when it stops.
- **Stronger catch-up** (T5) removed with its code.
- **One summary per session**: the summary written at a pause is replaced by the next one (the next pause
  or the end of the stream): the `.txt` is read back and written again up to where it began, as the
  Vita's file calls have no truncate (`cut_file()`).
- **Settings**: a test turned on shows "Recommended: Off" as its tag.

## What the tests of 1.7.0-beta.4 showed (15 to 21 December 2026)

Final Fantasy IX at 60 frames a second, 960 x 544, Smooth unless stated, about 9 hours of play over 17
sessions with their logs (the workbook's rows 127 to 133).

- **Adaptive Smooth (T13)**: no effect measured. 2 h 40 with it, 1 h 20 without: refreshes without a new
  frame in the seconds with a late frame, 4.9 a second with it against 5.2 (1.9 against 2.0 in calm
  seconds); 42 ms on the Vita side against 41. Removed in rc.1.
- **The best Smooth sessions so far** (20 December, morning and evening): 57.7 and 57.6 new frames a
  second, 0.19 and 0.17 late frames a second, 2.1 and 3.5 sound gaps a minute; 116 ms in game over 5
  reliable presses.
- **Test page** (press to picture): 82.6 ms in Lowest latency and 82.7 in Smooth on 15 December (the
  PC's part 51 to 58 and 40 ms, decoding 11 ms each time); 116 ms on 18 December and 99 ms on 19 December
  in Smooth, the difference in the PC's part (83 and 57 ms). In game, the PC's reaction (from the press
  sent to the first packet of its answer, without the ping and the encoding) has a median of 78 ms over
  132 reliable presses (64 to 107 between the quartiles).
- **Wi-Fi collapse** (19 December, 23:13 to 23:25): 40 to 80 % of the video packets lost during the
  blackouts while the sound came through, 143 key frames in 4 min 42, blackouts up to 33 s. The PC
  captured normally: the link failed, not the stream.
- **Sound**: the 31 `Audio packet queue overflow` lines of moonlight-common-c all come right after a Wi-Fi
  freeze, when the sound that waited arrives at once (30 packets of 5 ms is the queue); the low-latency
  sound drops sound piled up after a freeze anyway. Not changed.
- **Launch**: from the press on the home screen, two `/serverinfo` to open the PC, a third one and the
  `/applist` for the library, about 1 s in all before the launch request. The rest is on the PC's side:
  it answered the launch request in 5.3 s on 22 December, and the stream setup (RTSP) took 4 to 6.5 s in
  the sessions of 15 to 21 December.
- **On-screen keyboard** (22 December, on the Windows sign-in screen, eight tries from the quick menu and
  with START + left): `sceImeOpen` answered 0x80100703 (`SCE_IME_ERROR_INVALID_PARAM`) each time. The
  *Text* layout gave the keyboard no language (`supportedLanguages = 0`, not forced), the only parameter
  that differs from the fork the keyboard comes from (AorsiniYT/vita-moonlight-motion: English or Spanish,
  forced); SDL gives one too (English, not forced).

## Changes of 1.7.0-rc.1

- **Decoder**: `decode_spacing` and `two_step_decoder` are no longer settings: `config_decoder_tuned()`
  (`src/config.h`) turns both on for every display but Paced, the values the profiles set in beta.4. The
  rows, their help, their keys in the settings file and their place in the start settings compared at a
  resume are gone; the stream's header line and the press-to-picture file still print them.
- **Adaptive Smooth** removed: the setting, the quick menu row (`QM_ADAPTIVE`), `vitavideo_set_adaptive_
  smooth()`, the reserve in `slot_pick_for_display()` (a backlog counts from 2 frames again, as before
  beta.4), `adapt_keep_reserve()` and `adapt_backlog_from()`, the CSV column `adapt_on` and its summary
  line. The late frames stay (`adapt_lateness()`, column `late_arr`).
- **Tests (beta)** category removed (`CAT_TESTS`, `SETTINGS_CAT_TESTS`, `ui_settings_tests_on()`); the
  home screen's Settings preview gives Touch and Advanced two columns each.
- **Keyboard**: with the *Text* layout, `supportedLanguages` is the language of the menus (English, French
  or Spanish) and `languagesForced` stays false; a refusal is tried once more with English, forced. The
  input buffer is `SCE_IME_MAX_PREEDIT_LENGTH + 4 + 1` characters, the work area word-aligned.
- **Launch**: `host_open()` notes when it read the status; `ui_connected_menu()` does not read it again
  within 3 s (`HOST_STATUS_FRESH_US`), and shows a moon with *Reading the games of the PC...* before the
  `/applist` of a launch from the home screen. Adding a PC (pairing) clears the note.
- **One .txt per stream**: `log_session_mark()` at the start of `start_stream()` notes where the log stands
  (bytes taken into the ring so far, which reach the file in that order); `write_summary()` ends with
  `log_copy_session()`, which empties the ring into the run's file and copies it from that place. The
  writer thread and the copy share a lock on the file.
- **Controls**: a whole-session histogram of the interval between two controller reads (0.1 ms buckets,
  gaps of a second or more left out), in the summary and in a log line at the end of the stream.
