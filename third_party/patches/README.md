# Patches applied to vendored libraries

## moonlight-common-c

`third_party/moonlight-common-c` is a copy of
https://github.com/moonlight-stream/moonlight-common-c at commit e2722dc
(12 Oct 2026), with its `nanors` submodule (https://github.com/sleepybishop/nanors,
commit b1e3c22; only the files the build uses) copied in place, and the patches
below applied in order.
It was a submodule before; it is copied so that the build does not depend on a
patch step.

| Patch | Origin | What it does |
|---|---|---|
| 0001 | juanjsebgarcia/moonlight-common-c, branch reorder-window | Holds the next frame's packets briefly while the current frame waits for late packets, instead of dropping the current frame at once. |
| 0002 | juanjsebgarcia/moonlight-common-c, branch reorder-window | Adds `LiSetVideoReorderWaitUs()` to set or turn off that wait. |
| 0003 | this fork | Vita hooks: `LiVitaThreadStarted()` called by each new thread (priority and core, see `src/thread_policy.c`), a 512-packet video receive queue with the granted socket buffer logged, and counters for out-of-order packets and frames repaired or lost by FEC. |
| 0004 | this fork | Statistics: every video packet received, holes in the RTP sequence and packets that filled one late (lost packets = holes - late), in `LiGetRTPVideoStats()`; `LiVitaInputSent()`, called after each controller packet went out with when it was made and when it was sent. |
| 0005 | this fork | `LiVitaDecodeQueueSize()`, asked when a stream starts: how many complete frames may wait for the decoder (15 upstream; 60 here since 1.7); the queue overflow log line gives the frame number. |
| 0006 | upstream, October to December 2026 | Fixes chosen in the 109 commits that followed e2722dc, listed below. |
| 0007 | this fork | After a lost frame: `LiVitaContinueOnLoss()`, asked at each loss, lets the next frames through, damaged, until the key frame comes; and a key frame that has not come after half a second is asked for again (upstream asks again after 120 lost frames, two seconds at 60 a second). Tested by `tools/tests/test_loss.c`. |
| 0008 | this fork | The exchanges that start a stream (RTSP): the answer is read until it is whole, as its length tells, and no longer until the PC closes the connection; each exchange logs how long it took to connect, to be answered and to be read. |
| 0009 | this fork | The locks and waits of its threads, on the Vita: `LiVitaKernelWaits()`, asked when one is made, takes the kernel's own instead of pthread's, whose `pthread_cond_wait()` wakes up every 500 us (in the Vita SDK's pthread-embedded) whether there is something to do or not. |

What 0006 takes from upstream, and why:

| Commit | Fix |
|---|---|
| 970b072 | a controller packet used after it was freed (a stream ended with one still queued, or a full input queue) |
| 448b2c6 | mouse moves that arrive while others are being sent could keep the sending thread from ever ending its turn |
| 632b66f | packets rebuilt by the error correction take the size really received, not the size asked for |
| 7e101c2 | a video packet announcing more pieces than the error correction can hold is refused |
| 41cedb8, e80a786 | only a disconnection sent by the PC of this stream ends it |
| 134eee4, 7bf16de, 2e18599, ee160c9 | the lookup of the Internet address checks who answers and what |
| 5ec8397 | memory leaked at each start when the PC repeats an option |
| 4aa7ea4 | the sound socket closed twice when the sound cannot start |
| 18922a1, 49c361a | empty sound packets are refused |
| a84a69a | an event cleared without its lock |
| 348d5d1 | memory leaked when a stream ends while a frame is being queued |
| bf71226, e64327c, ae6633e, 0b4a44d | the state of the frame being received: bounded, under a lock (two threads changed it), and reset at each start |

Not taken: the removal of old servers, pairing inside the library, statistics as atomics, intra refresh
and the rest of the rework, which would replace code measured on the Vita for months without a gain
there.

To move to a newer upstream version: copy the new sources over, copy nanors
again, and apply the patches in order (`patch -p1`).

## qrcodegen

`third_party/qrcodegen` is an unchanged copy of the C version of
https://github.com/nayuki/QR-Code-generator at commit 9a217d4 (3 Nov 2026), under
the MIT licence written at the top of its files: the QR code of a session's
report (`src/gui/report_screen.c`).

## mdnsniff

`third_party/mdnsniff` is a copy of the two files the build uses from
https://github.com/AorsiniYT/mdnsniff at commit 6496c32 (28 Jun 2025),
`udp_sniffer_vita.c` and `udp_sniffer_vita.h`, with its README (licence: "MIT
or similar", to be used citing the author). It was a submodule before; it is
copied so that this fork's changes are part of the build:

- the include of `common/debugScreen.h`, not used, is removed;
- the packets come from anything on the network, so a DNS name follows at most
  16 compression pointers, only inside the packet (a pointer to itself made the
  search loop for ever and froze the screen), and a record longer than its
  packet ends the reading. `tools/tests/test_mdns.c` checks both, with 20000
  random and damaged packets.

The ENet submodule (`third_party/enet`) stays at dea6fb5: the next commit
(aca8784) does not build for the Vita (`in6addr_any` is not declared).

## libvita2d

`third_party/libvita2d/vita2d.c` is that file of https://github.com/xerpi/libvita2d at commit a8f15ab
(MIT licence, kept next to it), with `utils.h`, which it includes. The rest of the library is the
SDK's: linked after this file, it finds these functions already there. The patch
`libvita2d/0001-smoothing-on-and-off.diff` adds `vita2d_set_smoothing()`: a second set of render
target, surfaces and fragment programs without multisampling, so that the game's frames are drawn
without the 4x smoothing the menus need (a multisample mode is otherwise chosen once, for
everything).
