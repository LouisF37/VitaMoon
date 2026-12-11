Install `vitamoon-v1.7.0-beta.1.vpk` with VitaShell. VitaMoon has its own title ID (`VMOON0001`): it installs next to Moonlight without changing it.

What the three weeks of tests of 1.6 decided (23 November to 11 December 2026, Final Fantasy IX at 60
frames a second, at home and over the Internet), three options aimed at the frames the decoder keeps,
and the menus. Details: [docs/design/tests-1.7.md](https://github.com/LouisF37/VitaMoon/blob/v1.7.0-beta.1/docs/design/tests-1.7.md).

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
