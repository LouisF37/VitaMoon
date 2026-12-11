# Tests of 1.7

What the three weeks of tests of 1.6 decided (23 November to 11 December 2026, Final Fantasy IX at 60
frames a second, 960 x 544, at home on the Vita's 2.4 GHz Wi-Fi and over the Internet), and the three
options of 1.7.0-beta.1 that try to lower the delay left. The figures come from the `stats` files, the
logs and the frame traces of those sessions, gathered in the test workbook.

## What 1.6 decided

| Setting | Decision in 1.7 | Measured |
|---|---|---|
| Profile and display | *At home* (Smooth display, every option on) stays the default; *Lowest latency* stays offered | Smooth costs one frame: 88 ms on the Vita side against 70, 166 ms on the test page against 149, 183 ms in game against 166. It removes the stutter: 57 new frames seen a second against 46 to 51 in Low latency, where 16 to 22 % of the refreshes repeat a frame. Louis rated Smooth 4/5 and Low latency 3.5/5, and did not feel the 10 ms between them that day |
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
