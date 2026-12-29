# Streaming

From the PC's packets to the Vita's screen and speakers. The source files are named in each section.

## Network: moonlight-common-c and its patches

`third_party/moonlight-common-c` is a copy of the upstream library (commit e2722dc, October 2026) with
seven patches, listed in [third_party/patches/README.md](../../third_party/patches/README.md):

1. **Reorder window** (juanjsebgarcia): on Wi-Fi about 10 % of video packets arrive out of order on a
   Vita. Upstream gives a frame up as soon as a packet of the next frame arrives; the patch holds the
   next frame's packets for a short time (setting *Wait for late packets*, default 20 ms) so that the
   late ones can complete the current frame. Without it, each abandoned frame freezes the picture
   until the next key frame: about 13 frames on juanjsebgarcia's host, whose encoder (Sunshine with
   Intel Arc QSV, H.264) offers no reference frame invalidation to shorten that wait.
2. `LiSetVideoReorderWaitUs()` to set or turn off that wait.
3. **Vita hooks**: a callback on every thread start (priority and core), a 512-packet receive queue
   (the Vita grants 512 KB of socket buffer whatever is asked), and counters for out-of-order packets
   and frames repaired or lost by FEC, shown in the statistics.
4. **Measurements** (1.6.0-beta.3): every video packet received, holes in the RTP sequence and the
   packets that filled one late, and a hook after each controller packet went out
   (`LiVitaInputSent()`, the time from VitaMoon's hand-off to the network).
5. **Frame queue** (1.6.0-beta.4): `LiVitaDecodeQueueSize()` sets how many complete frames may wait
   for the decoder (15 upstream, 60 since 1.7, the test T6 of 1.6): after a Wi-Fi freeze,
   an overflow throws every queued frame away and waits for a key frame.

6. **Upstream fixes** (2.0.0-beta.1): 20 commits chosen among the 109 that followed e2722dc; the list and
   the reasons are in the patches' README.
7. **After a loss** (2.0.0-beta.1), in `VideoDepacketizer.c`. Sunshine offers no reference frame
   invalidation with an Intel encoder, so each lost frame stops the picture until a key frame, asked for
   at the first whole frame that follows. A key frame that has not come 500 ms later is asked for again
   (upstream: after 120 frames). With *Keep going after a loss*, `LiVitaContinueOnLoss()` lets the frames
   that follow the loss through while the key frame is on its way; never before the first key frame, nor
   when the lost frame was one, and a decoder error brings back the wait. `tools/tests/test_loss.c`
   checks all of it on the real file.

The FEC is [nanors](https://github.com/sleepybishop/nanors), whose ARM NEON path the Vita toolchain
selects. The upstream update also stops reporting losses speculatively when reference frame
invalidation is off, as it is by default in this app.

## Video: decoding

`src/video/vita.c`, `vita_submit_decode_unit()`, on moonlight-common-c's `VideoDec` thread (no
`CAPABILITY_DIRECT_SUBMIT`): the network threads only read and repair, they never wait for the decoder
or the screen. dubleyu/vita-moonlight-relay found this separation to be the change that mattered most
on a home network.

1. The frame's buffers are concatenated; the SPS goes through `gs_sps_fix()` (`libgamestream/sps.c`),
   which sets the low-latency hints (one reference frame, no reordering, a single buffered frame).
   An SPS that cannot be parsed or rewritten is passed through unchanged.
2. `sceAvcdecDecode()` writes the picture straight into a texture: RGBA, or with *Fast colour decoding*
   NV21 into a `YVU420P2_CSC0` texture that the GPU converts while drawing (BT.601 limited range, which
   the app asks the PC for).
3. **Decoder catch-up** (method from VitaRPS5): the hardware decoder returns at most one picture per
   call, so a call that returns none leaves a picture inside for good, one frame of delay each time.
   When pictures are held back, an extra call with an empty access unit takes one out.
4. The picture is handed to the display thread through a pool of textures (3 "slots")
   so that the decoder never writes into the texture being drawn.

5. **The decoder's signal** (*Advanced*, on trial in 2.1, off by default). The last argument of `sceAvcdecDecodeAuInternal()`
   is a time to wait, in microseconds ([hardware.md](hardware.md#the-video-decoder)): with 12.5 ms the call sleeps until the
   picture is ready, instead of coming back at once to ask every 0.5 ms. Never when three frames wait or more; the reads stay
   as a fallback. A refusal, or fewer than half of 240 waits that end with their picture, turns it off for the stream.

**A picture that stops** while the connection holds (`src/reconnect.h`, looked at ten times a second by `src/gui/play.c`): a
key frame is asked for after 4 s, the stream is started again after 10 s, once. It may do so again only after a minute of
pictures: a PC that sends nothing would otherwise make it go round. GreenVita waits 4 and 8 s.

## Video: display modes

Set by *Settings > Picture > Display*, for all the games or for one. Buffer flips always wait for the vertical
blank (vita2d's `NEXTFRAME`), so no mode tears.

| Mode | Who draws | Which frame | When |
|---|---|---|---|
| Smooth (default) | `vid_display` | the oldest waiting, one per refresh; a lasting backlog is trimmed | just in time: the thread sleeps after each blank until only the drawing budget is left |
| Lowest latency | `vid_display` | the newest, at once (older ones dropped) | as soon as it is decoded, at most two draws per refresh |

**Just-in-time drawing** (*Smooth*): vita2d waits for the next refresh to show a flip, a
median 6.5 ms measured by juanjsebgarcia, during which a newer frame may arrive and the one drawn is
replaced (18 % of frames in his measurement). Picking the frame late in the refresh, with the
drawing budget measured on the fly (3.5 to 12 ms), shows the newest frame at the earliest flip.

**Direct display** (*Advanced*, on trial in 2.1, off by default; idea of [GreenVita](https://github.com/michalkrol/green-vita)).
In *Smooth*, at 960 x 544, with nothing to write over the game, the decoder writes RGBA into a buffer of the size of the
screen, given to it with `sceDisplaySetFrameBuf(NEXTFRAME)`. The picture is chosen 1.5 to 4 ms before the refresh, instead of
the time to draw it plus a margin, and the graphics chip rests.

- *The screen reads the decoder's own buffer*, which must not be written in until the refresh after another one was given.
  `src/video/scan_out.h` keeps it aside; hence a fourth buffer. The count of refreshes is read **after** the picture was
  given: read before, a refresh in between would free the old one too soon.
- *Anything over the game needs the chip*: that picture is then drawn as usual. A picture drawn by vita2d reaches the screen
  from a thread of its own: the one it replaces waits for two refreshes.
- *Each buffer is two textures*, RGBA and NV21, so that the option can change during a stream.
- *At the end of a stream* the screen is taken off those buffers before they are freed.
- Expected from replays of 12 traces: 4 to 6 ms less at equal smoothness. **Not measured on a Vita.**

## Video: the Paced display

Removed in 2.0.0-rc.4 (over all its sessions, a little more regular than *Smooth* for 11 to 23 ms more delay). It was
`src/video/pacing.c`, tested by `tools/tests/test_pacing.c`. Idea from dubleyu/vita-moonlight-relay
(fixed 12 ms buffer); the adaptive part is this project's.

- A frame is due at an anchor on the Vita clock plus the time between its capture and the anchor
  frame's capture on the PC (moonlight-common-c's presentation time). The display thread shows, at each
  refresh, the newest frame due by the next flip.
- A frame must be ready its drawing budget before it is due, otherwise it counts as late.
- Every 2 s, the slowest frame of the window decides: late, the anchor moves later (back to the
  margin); waiting more than the margin plus 2 ms, it moves earlier; in between it stays, so that due
  times do not slide back and forth across a refresh. At most 4 ms per window, which also follows a PC
  clock drifting from the Vita's.
- The margin starts at 12 ms, grows by 4 ms after a window with two or more late frames and shrinks by
  2 ms after five without, between 4 and 33 ms.
- A large jump of the PC's clock (pause, stall, new stream) re-anchors on the frame at hand; when a
  waiting frame had to be overwritten, the newest is shown at once and becomes the anchor.

What the simulations show (60 s to 120 s streams, 59.94 Hz screen): an even cadence with up to 15 ms
of jitter (no repeated frame, about one frame in a thousand dropped, the PC sending 60.00 fps to a
59.94 Hz screen), a bounded wait with a PC clock 200 ppm or 0.1 % off either way, the first frame
after a 3 s pause shown within 3 refreshes. The cost: the margin adds a few milliseconds over
*Smooth*, and with a 59.94 fps stream it can add a whole refresh depending on the phase.

## Audio

`src/audio/vita.c`, on moonlight-common-c's `AudioDec` thread (`CAPABILITY_SLOW_OPUS_DECODER`).

- **Classic** (original): 20 ms blocks to a blocking port, two blocks in turn so that a block is never
  rewritten while it plays. After a stall, audio queued beyond 60 ms is decoded but not played
  (dubleyu/vita-moonlight-relay), so the sound does not stay behind the picture.
- **Low latency** (default): decoded audio goes into a ring buffer, and a dedicated thread feeds a
  5.33 ms port. What is kept ahead, the reserve, follows the network (`src/audio/reserve.h`, below).
- Opus gives floating point; `src/audio/sound_out.h` turns it into what the port plays, four samples at a time, with the very
  rounding of the library's own function, which calls `lrintf()` for each sample. *Louder sound* comes in between: a gain of
  1.25 or 1.5 that comes down within 1 ms when a block would go over the top, and rises again 0.2 s after.
- A lost packet is replaced by Opus concealment in both modes. Only stereo is supported.

**The reserve** (2.0.0-rc.4). It starts at 30 ms and goes at once to the longest wait between two packets of the
last quarter of an hour, plus 6 ms, up to 80 ms. It comes down by 1 ms every 10 s when less is enough. A
stream started again keeps what the one before learned.

- *Why a quarter of an hour.* Every ten minutes, for about ten seconds, the packets are held up some 45 times
  for 40 to 70 ms. It was found in every session it was looked for in, since the first traces of December. It
  comes from the PC's side, most likely its Wi-Fi looking for other networks. Up to rc.3 the reserve grew
  by 5 ms at each gap, to 50 ms, and forgot between two of these moments: each was heard as some forty gaps.
- *Why 80 ms.* Gaps in 10 minutes, by the most the reserve may hold, computed on the packets of
  recorded sessions:

  | At most | 50 ms | 60 ms | 70 ms | **80 ms** | 100 ms |
  |---|---|---|---|---|---|
  | An irregular Wi-Fi | 62 | 29 | 15 | **10** | 6 |
  | A steadier one | 32 | 11 | 2 | **1** | 1 |

  Past 80 ms little is gained. Sound is noticed as late from about 125 ms after the picture (ITU-R BT.1359),
  and the picture has its own delay on the Vita. A wait of more than 100 ms is a cut that no reserve
  would cover: it is not remembered.
- *How it changes.* A reserve too small grows by 2.5 to 7.5 ms played twice, at most twice a second; one too
  large is trimmed. Both join two places that sound alike, over 1.3 ms.
- *What is left.* At a gap the sound fades out over its own end played backwards, and fades in when it comes
  back, instead of stopping dead.

The code itself, given the same packets (`tools/tests/test_audio.c` runs it on a simulated clock): 55 and 29 gaps in
10 minutes with rc.3, 9 and 1 with rc.4, for a reserve of 78 and 72 ms on average. **To be heard on a Vita.**

## Input

`src/input/vita.c`: the input thread reads the controller once per sample (*Read the controls in step
with the Vita*, juanjsebgarcia) instead of every 2 ms, then touch, and sends what changed. A pause or
the end of a stream releases on the PC every button, stick, mouse button and touch still held
(pointer fix from dubleyu/vita-moonlight-relay).

## Statistics

`src/video/stream_stats.c`. Hooks on every stage update lock-free counters; a thread writes one CSV
line per second and the overlay's one line (frames shown per second, receive to screen, bitrate). The `.txt` of each session holds the settings, the Wi-Fi state,
the column legend and, at the end, percentiles over the whole session (receive to screen, interval
between shown frames, hardware decode) and the share of frames shown late or repeated. The log gets
one line a minute.

Added in 1.6.0-beta.3, to tell where a delay or a stutter comes from (the legend of the `.txt` has
every column):

- **Network**: video packets received, holes in their sequence and those filled late (patch 0004),
  so lost packets and not only lost frames; the size of the frames (a still picture gives tiny ones);
  the speed at which the packets of a large frame arrive (its bytes over first to last packet), the
  Wi-Fi's real pace.
- **Cadence**: each frame carries the PC's capture time. The gap between two captures shows a game
  or a Sunshine that skipped (over 1.5 frame times); the difference between the gap of two arrivals
  and the gap of their captures is what the network and the PC's sending made irregular.
- **Delay of each second**: the median and 95th percentile of first packet to screen, not only the
  average and the maximum; the smallest capture + encode time on the PC.
- **Controls**: gap between two controller reads, read to hand-off to moonlight-common-c, hand-off
  to the network (`LiVitaInputSent()`).
- **Threads** (`thread_stats.c`): for video and sound reception and decoding, display, sound output,
  controls, their sending and the control stream, the time each ran during the second
  (`SceKernelThreadInfo.runClocks`) and how often it was interrupted or pushed aside. A core that
  saturates, or a thread kept waiting, shows at the moment of a stutter. (VitaRPS5 also reads the
  data waiting in the socket, through `sceNetGetSockInfo()`, which is undocumented and needed a
  self-check there; it is left out.)
- **Markers**: *Quick menu > Mark this moment* numbers the second in the CSV and logs when the menu
  was opened, to find a moment felt during play.
- **The Vita's clock** on each line, to line it up with Sunshine's log or PresentMon on the PC.

**In-game delay meter** (`press_logic.h`, `press_meter.c`; the idea of VitaRPS5's `PIPE/PRESS`,
written again): on a quiet screen such as a game menu, the frames are small and the PC's answer to
a press is the first frame suddenly much larger (three times the second largest of the last eight
calm frames, and 1.5 KB more). It is matched to the oldest press waiting; the burst of movement that
follows is not taken for other answers. Each measured press gives, from the controller read: the
answer's first packet (the PC's whole part: network both ways, the game's reaction, capture,
encoding), the frame complete, a picture of it out of the decoder, on screen. The presses travel from
the input thread to the decode thread and on to the display thread through single-producer rings,
so no thread waits for another; `session-<date>-presses.csv` gets one line per press, the `.txt`
the percentiles of the unambiguous ones. It needs a still screen: anything else that changes the
picture a lot at once (an animation, a repair after losses) can be taken for an answer, which the
counts of answers with no press waiting reveal. The press-to-picture test of the quick menu
(`latency_test.c`) is the one to use with the test page; the meter ignores its presses.

Added in 1.6.0-beta.4:

- **Frames on screen, every display**: refreshes that showed a new frame (`new_vis`), those that did
  not (`no_new`), and flips never seen (`superseded`: two flips queued before one vertical blank, the
  Low latency display's case, where the screen shows only the second); the time from a flip to the
  refresh that shows it (`slack_p10_us`, `slack_p50_us`). The 1.6.0 tests had to work these out by
  hand from the intervals between flips.
- **Stalls**: no frame for 100 ms or more writes a `stall` log line when the next one arrives (how
  long, frames lost, frames waiting behind it, ping) and the CSV column `stall_ms`.
- **Wi-Fi in dBm** (`SCE_NETCTL_INFO_GET_RSSI_DBM`), written as the system gives it, next to the
  percentage.
- **Each press** also gets the ping and the answering frame's capture + encode time, and from them
  what the PC took to react (`pc_react_us` = first packet - press sent - ping - capture and
  encoding). An answer must start within 0.4 s (1 s before: later jumps were other movements), and
  the totals keep only the reliable presses: in order, unambiguous, made on a still screen.
- **Frame trace** (Quick menu > *Trace every frame for 5 min*, `frame_trace.c`,
  `frame_trace_logic.h`): one line per frame in `session-<date>-trace.csv` with every step from the
  PC's capture to the refresh that shows it. The decode and display threads fill a ring of 512
  records; the statistics thread writes each one 3 s later.
