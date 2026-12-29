# The Vita's hardware: what a streaming client can still get out of it

A study of 25 December 2026, for VitaMoon and for VitaPlay (the PS5 client, another project): each chip a picture or a
press goes through, what the two apps already use of it, and what is left. **Nothing here was coded then.** Each line says
how it is known: *read* in public sources, *measured* on a Vita (by whom), or *simulated* on frame traces recorded with
VitaMoon 1.7.

Since then, 2.1.0-beta.1 has coded two of the leads, off by default: the decoder's signal, and the pictures given to the
screen without the graphics chip ([streaming.md](streaming.md#video-display-modes)).

## In short

| Lead | Expected | Known from | State |
|---|---|---|---|
| [Read the buttons from the controller chip](#the-buttons) | a press seen 8 to 10 ms sooner, 17 at most | measured by two other homebrews; the cause confirmed in 51 sessions of VitaMoon | needs a small kernel module; proposed |
| [A shorter reserve before the screen refreshes](#the-reserve-of-the-smooth-display) | 2 ms with the safety margin alone, 5 to 6 ms with the lighter frames of 2.0 | simulated on 6 traces, as smooth as before | first half in 2.0, to be measured; the rest proposed |
| [Wait for the decoder's signal instead of asking it again](#the-video-decoder) | about 0.6 ms, 8 calls fewer for each picture | read; the interval measured in 24 sessions | on trial in 2.1.0-beta.1 |
| [The decoder's low-delay modes, in the program that has them](#the-video-decoder) | not known, perhaps nothing | read: why they were refused in 1.6 | a test to propose |
| [Keep the GPU under 166 MHz](#the-brightness) (VitaPlay) | the screen at its full brightness instead of 77 % | read, and measured by a plugin that lifts the limit | VitaMoon is fine by default; to check in VitaPlay |
| [Lock the screen to the stream](#the-screen) | 1 to 2 ms at equal smoothness | simulated | **not worth it** |
| [A faster clock for the decoder](#the-video-decoder) | nothing: it already runs at its maximum | read | **closed** |

## The chips on the way

| Chip | What it does here | Its limits |
|---|---|---|
| Main processor, 4 ARM Cortex-A9 cores (3 for an app), 333 MHz by default, 444 at most for an app | network, repair of lost packets, sound, menus | not saturated in any session |
| VIP, two small Toshiba cores with picture units | decodes H.264 | 222 MHz; H.264 only, up to the High profile: no H.265, no AV1 |
| Venezia, eight Toshiba cores | sound and JPEG pictures; H.264 only when a program asks for it | 333 MHz, 166 by default |
| IFTU, the display's converter | turns the decoder's pictures into textures, then feeds the screen | from an app, the screen only takes RGB |
| GPU, SGX543MP4+ | draws the picture and what lies over it | 111 MHz by default for homebrew, 222 at most |
| Ernie, the system controller | reads the buttons and the sticks | asked once a refresh by the system |
| Marvell 88W878S | Wi-Fi and Bluetooth | 2.4 GHz only, one antenna, 20 MHz: 72 Mbit/s on the air at best |

## The buttons

The system asks the controller chip for the buttons **once per refresh of the screen**, in the handler of the vertical
blank (`SceCtrl`). Reading them more often in an app (`sceCtrlPeekBufferPositive` every 2 ms, as VitaPlay does) gives the
same sample again. The rear and front touch panels are asked at the same moment.

- *Measured* with VitaMoon: over 51 sessions, the longest gap of a second between two samples has a median of 17.4 ms and
  never went under 16.9. A press waits 0 to 16.7 ms, 8.3 on average, before any software sees it.
- *Read*: the chip answers with the state of its pins at the moment it is asked, without a filter.
- *Measured* by [fpsvita](https://github.com/esp1esp1/fpsvita): a press is in the driver's copy of the chip's answer 0, 10
  and 17 ms (least, mean, most) before SceCtrl shows it. [VitaPad-NG](https://github.com/bclarke123/VitaPad-NG), which
  reads the chip every 4 ms, says about 10 ms sooner on average.

Only a kernel module can read it. VitaMoon's program already has the rights to load one (it is signed with the shell's
identifier, `0x2800000000000001`), and so has VitaPlay (`UNSAFE`). What it must respect, learnt by those two projects:

- **stop before the Vita goes to sleep.** A read under way at that moment blocks the controller chip's queue for good:
  the console freezes, and the forced restart can damage the system's database (seen by fpsvita, then solved);
- fall back on SceCtrl for a button that disagrees with it for more than 100 ms (VitaPad-NG), and altogether when a
  read fails;
- run only during a stream.

The sticks can be read the same way, by a slower command. fpsvita had its crashes there: buttons first.

VitaPad-NG has no licence file, so its code can be read but not copied. fpsvita is under GPL-3.0.

## The reserve of the Smooth display

The Smooth display picks its picture as late as it can: the time to draw it, plus a margin, before the refresh. In the 28
Smooth sessions of December that reserve is **9.2 ms: 4.7 to draw, 4.5 of margin**, close to the margin's ceiling of 5.

- The margin grows by 0.5 ms at each late picture and shrinks by 0.1 ms every 10 s. With the 1.4 late pictures a minute
  of these sessions it can only climb.
- *Measured* on 202,222 pictures of 12 traces: apart from those drawn under the open in-game menu, about one in a
  thousand takes more than 6 ms to draw. A reserve of 7 ms would lose about one refresh a minute.
- 2.0 no longer smooths the edges of the game's picture, which was most of the drawing time: to be read in
  `render_avg_us` and `budget_avg_us` of the first sessions.

*Simulated* on six traces (103,000 pictures), from the first packet to the screen; the model gives 42.5 to 46 ms where the
Vita measured 42 to 47:

| Reserve | Mean delay | New pictures a second |
|---|---|---|
| 9.2 ms (1.7) | 43.5 ms | 56.7 |
| 4 ms | 37.9 ms | 56.6 |

Going further means no drawing at all: the decoder writes RGB straight into a buffer that the screen shows. The screen
accepts it, but the decoder's conversion then costs more, and nothing can be written over the picture. 1 to 3 ms more at
best: after the rest, if at all. *(28 December: VitaPlay's pictures, in RGB, cost its decoder no more than VitaMoon's do; the
gain expected becomes 4 to 6 ms, on trial in 2.1.0-beta.1.)*

## The video decoder

**It already runs at its maximum.** The driver sets the VIP's clock from a level kept for each app, and that level starts
at the highest, 222 MHz. An app has no call to change it, and has nothing to gain from one.

**9 to 11 ms for a picture is the chip's own time.** 1080p at 30 pictures a second, what the chip is made for, is 4 µs for
a block of 16 x 16 pixels: 8.3 ms for 960 x 544, before the conversion of the picture. What is left is around it:

- **The last argument of `sceAvcdecDecodeAuInternal` is a time to wait, in microseconds**, not a state, as every homebrew
  that uses it takes it (VitaMoon and VitaPlay included, which give 0: do not wait). With a real value the call sleeps
  until the picture is ready and returns at once. Today VitaMoon asks again every 1.25 ms, 7.8 times for each picture:
  it learns about 0.6 ms late on average that the picture is there. The get-picture call ignores the value; the signal
  of an earlier picture can end a wait too soon, so the reads stay as a fallback.
- **Low-delay modes 2 and 4 exist only in the decoder's second program**, the one that `sceVideodecSetConfigInternal(2)`
  selects. This is why 1.6, which used the first program, saw them refused (`0x80620002`). Mode 2 has the call wait
  for the decoder's two cores to finish; mode 4 enlarges two of its queues. Neither changes the decoding itself:
  little is expected.

## The screen

The panel's timing is read again by the system at each refresh, so a kernel module can lengthen one refresh by a few
lines (fpsvita runs the panel from 30 to 60 Hz this way, measured on the OLED model and on the Slim). For streaming, that
could slide the refresh until it falls just after the pictures arrive.

*Simulated* on the same six traces, with the stream asked for at 59.88 pictures a second and corrections of 0.5 ms at most
for a refresh: at equal smoothness the lock gains 1 to 2 ms, and nothing once the display drops its waiting pictures
faster. The unevenness of the Wi-Fi decides, not the phase of the screen. It would also mean changing the panel's timing
from a kernel module. Not worth it.

## The Wi-Fi

Nothing to gain in software, and three things not to undo:

- the system's Wi-Fi thread has priority 62; the streaming threads are at 64, just below. They must stay there;
- the chip already groups packets (A-MPDU) and uses the short interval between them;
- its power saving, *Use Wi-Fi in Power Save Mode* in the Vita's settings, makes the access point hold packets back.
  VitaMoon warns about it.

`scePowerSetUsingWireless`, which VitaMoon called a Wi-Fi boost, is none: an app is counted as using the Wi-Fi from its
start, and this only matters for the brightness, below.

## The brightness

When an app that uses the Wi-Fi has the GPU at **166 MHz or more, the system limits the screen to 77 % of its brightness**
(`0xc4ec` out of `0x10000`), to spare the battery and the heat. The plugin
[NoPowerLimits](https://github.com/Electry/NoPowerLimitsVita) exists to lift it, which confirms it on a console.

- VitaMoon leaves the GPU at 111 MHz: full brightness. *Full speed* (Advanced) brings the limit, which its help should
  say.
- VitaPlay sets the GPU to 222 MHz when it starts: its screen is limited to 77 %, unless that plugin is installed. The
  game's picture drawn without edge smoothing should not need more than 111 MHz.

## For VitaPlay

Same chips, so the same leads:

- the brightness, above: the one that shows most;
- the buttons: its reads every 2 ms cannot see a press before the next refresh either;
- the decoder's signal: it asks again every 0.5 ms as VitaMoon does;
- the drawing: the game's picture is still drawn with 4x edge smoothing, which VitaMoon removed in 2.0, and claimed 7 ms
  before the refresh (`LATE_DRAW_MARGIN_US`).

The Vita has a chip for AES (DMAC5), but at 10 Mbit/s the decryption is a small part of one core, and each packet would
cost a system call: not worth it.

## Sources

- [VitaEMU](https://github.com/SonicMastr/VitaEMU) (6903567), hardware notes and archived pages of the HENkaku wiki;
  [psp2](https://github.com/shoui520/psp2) (26e0d8a), a public reconstruction of the system software, read as
  documentation: no line of it is in VitaMoon.
- [fpsvita](https://github.com/esp1esp1/fpsvita) (859a420) and
  [VitaPad-NG](https://github.com/bclarke123/VitaPad-NG) (bfecfd2) for the buttons and the panel;
  [NoPowerLimits](https://github.com/Electry/NoPowerLimitsVita) for the brightness.
- [PlayStation Vita Architecture](https://www.copetti.org/writings/consoles/playstation-vita/), Rodrigo Copetti, for the
  whole.
- [vita-headers](https://github.com/vitasdk/vita-headers) for the names of the calls.

A reconstruction can be wrong where nobody checked it on a console. Of what is above, only the buttons, the panel and
the brightness were seen on one by the authors named; the rest is to be proved by the log of a Vita before anything is built on it.
