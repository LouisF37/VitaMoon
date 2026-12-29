#!/bin/bash
# PC-side tests of the parts of the app that do not need a Vita: the sound output and its
# reserve, connection warning, adaptive Smooth test, press-to-picture test, in-game delay meter, frame trace, settings file, SPS rewrite, URL encoding, session
# percentiles, quick menu (buttons and fingers), log ring, title font coverage, waiting moon,
# start-up screen, order of the games, what the Games section says, sessions and their rating,
# connection test, report given to a phone, version numbers, update from the app, sounds of the menus, touch zones, rounded and empty covers, twinkling stars, trackpad tap and
# the Home and Away connections (addresses of a PC), what follows a lost frame, the exchanges that start
# a stream, the pairing key, the files that must not be lost and the list of the PCs, the controls released on the
# PC, the end of a stream during a pause, the requests given up and the waits of the stream's threads.
# Built with AddressSanitizer and UBSan.
#   VITASDK=/path/to/vitasdk tools/tests/run.sh
set -e
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
out="${1:-$here/out}"
: "${VITASDK:?set VITASDK to the Vita SDK folder (headers only are used)}"
mkdir -p "$out/inc"
# Only the Vita-specific headers: the SDK's C library headers must not shadow the PC's.
for d in psp2 psp2common vitasdk opus; do ln -sfn "$VITASDK/arm-vita-eabi/include/$d" "$out/inc/$d"; done
ln -sfn "$VITASDK/arm-vita-eabi/include/vita2d.h" "$out/inc/vita2d.h"

cc="gcc -std=gnu99 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -U_FORTIFY_SOURCE
    -Werror=implicit-function-declaration -Werror=incompatible-pointer-types -Werror=int-conversion"

$cc -fcommon -D__vita__ -I"$here" -I"$out/inc" -I"$root/src" -I"$root/src/audio" -I"$root/src/video" \
    -I"$root/third_party/moonlight-common-c/src" "$here/test_audio.c" -lm -o "$out/test_audio"
$cc -I"$here" -I"$root/src/video" "$here/test_latency.c" -o "$out/test_latency"
$cc -I"$here" -I"$root/src/video" "$here/test_press.c" -o "$out/test_press"
$cc -I"$here" -I"$root/src/video" "$here/test_trace.c" -o "$out/test_trace"
$cc -I"$here" -I"$root/src/video" "$here/test_netind.c" -o "$out/test_netind"
$cc -I"$here" -I"$root/src/video" "$here/test_adaptive.c" -o "$out/test_adaptive"
$cc -I"$here" -I"$root/libgamestream" -I"$root/src/video" -I"$root/src" -I"$root/third_party/moonlight-common-c/src" \
    "$here/test_misc.c" "$root/libgamestream/url.c" -o "$out/test_misc"
$cc -w -fcommon -D__vita__ -I"$here" -I"$out/inc" -I"$root/src" -I"$root/third_party/inih" \
    -I"$root/third_party/moonlight-common-c/src" "$here/test_config.c" "$root/src/config.c" "$root/src/safe_file.c" \
    "$root/third_party/inih/ini.c" -o "$out/test_config"
# The display of the game and its statistics as they are, in real time: 20 s. Their own words on the
# console are left out; the functions are aligned since vita.c reads the first bytes of the system's.
$cc -w -fcommon -falign-functions=16 -fno-sanitize=shift -D__vita__ -D_GNU_SOURCE -DVERSION_MAJOR=1 -DVERSION_MINOR=0 -DVERSION_PATCH=0 \
    -DVERSION_TEXT=\"v1.0.0\" -DBUILD_ID=\"test\" -DAPP_TITLE_ID=\"VMOON0001\" \
    -I"$here" -I"$out/inc" -I"$root/src" -I"$root/src/video" -I"$root/libgamestream" -I"$root/third_party/inih" \
    -I"$root/third_party/libvita2d" -I"$root/third_party/moonlight-common-c/src" \
    "$here/test_video.c" "$root"/src/video/{vita,stream_stats,latency_test,frame_trace,thread_stats,press_meter}.c \
    "$root/src/sessions.c" "$root/src/safe_file.c" "$root/src/config.c" "$root/third_party/inih/ini.c" -lm -lpthread -o "$out/test_video"

$cc -I"$here" -I"$out/inc" -I"$root/src/gui" "$here/test_quickmenu.c" -o "$out/test_quickmenu"
$cc -I"$here" -I"$root/src" "$here/test_log.c" "$root/src/log_core.c" -o "$out/test_log"
$cc -D__vita__ -I"$here" -I"$out/inc" -I"$root/third_party/mdnsniff" "$here/test_mdns.c" \
    "$root/third_party/mdnsniff/udp_sniffer_vita.c" -o "$out/test_mdns"
$cc -I"$here" -I"$root/src/gui" -I"$root/src" -I"$root/third_party/moonlight-common-c/src" \
    "$here/test_ui.c" -o "$out/test_ui"
$cc -I"$here" -I"$out/inc" -I"$root/src/gui" "$here/test_splash.c" -o "$out/test_splash" -lm
$cc -I"$here" -I"$root/src/gui" -I"$root/src/input" "$here/test_library.c" -o "$out/test_library" -lm
$cc -I"$here" -I"$root/src" -I"$root/src/gui" "$here/test_games.c" -o "$out/test_games"
$cc -I"$here" -I"$root/src" "$here/test_sessions.c" -o "$out/test_sessions"
$cc -Wno-format-truncation -I"$here" -I"$out/inc" -I"$root/src" -I"$root/src/video" -I"$root/third_party/moonlight-common-c/src" \
    "$here/test_report.c" "$root/src/report.c" -lpthread -o "$out/test_report"
$cc -I"$here" -I"$root/src" "$here/test_conn_test.c" -o "$out/test_conn_test" -lm
$cc -I"$here" -I"$root/src" "$here/test_wifi_rate.c" -o "$out/test_wifi_rate"
$cc -O1 -I"$here" -I"$root/src/video" "$here/test_scan_out.c" -o "$out/test_scan_out"
$cc -I"$here" -I"$here/fake" -I"$root/src/gui" "$here/test_text_batch.c" "$root/src/gui/text_batch.c" -o "$out/test_text_batch"
$cc -I"$here" -I"$root/src" "$here/test_option_test.c" -o "$out/test_option_test"
$cc -w -I"$here" -I"$root/src/audio" "$here/test_sound_out.c" -o "$out/test_sound_out" -lm
$cc -I"$here" -I"$root/src/input" -I"$root/third_party/moonlight-common-c/src" "$here/test_buttons.c" -o "$out/test_buttons" -lm
$cc -w -fgnu89-inline -fcommon -D__vita__ -I"$here" -I"$out/inc" -I"$root/src" -I"$root/third_party/moonlight-common-c/src" \
    "$here/test_input.c" "$root/src/input/vita.c" "$root/src/input/touchabsolute.c" "$root/src/input/shortcuts.c" \
    -lpthread -lm -o "$out/test_input"
$cc -w -fcommon -D__vita__ -I"$here" -I"$out/inc" -I"$root/src" -I"$root/third_party/moonlight-common-c/src" \
    "$here/test_connection.c" "$root/src/connection.c" -lpthread -o "$out/test_connection"
$cc -w -D__vita__ -I"$here" -I"$out/inc" -I"$root/src" -I"$root/libgamestream" "$here/test_http.c" \
    "$root/libgamestream/http.c" -lcurl -lpthread -o "$out/test_http"
# rename() as on the Vita: the C library deletes the file that has the name first
$cc -D__vita__ -Drename=vita_rename -I"$here" -I"$out/inc" -I"$root/src" -I"$root/third_party/inih" \
    -I"$root/third_party/moonlight-common-c/src" "$here/test_safe_file.c" "$here/safe_file_posix.c" "$root/src/safe_file.c" \
    "$root/src/device.c" "$root/third_party/inih/ini.c" -lpthread -o "$out/test_safe_file"
$cc -I"$here" -I"$root/src/gui" "$here/test_sounds.c" -o "$out/test_sounds" -lm
# its own folder and server in the place of the Vita's card and of GitHub
echo 'extern char test_app[200], test_api[100];' > "$out/inc/test_update_places.h"
$cc -w -DVERSION_TEXT='"v2.0.0"' -DAPP_TITLE_ID='"VMOON0001"' -DUPDATE_APP=test_app -DUPDATE_API=test_api \
    -DUPDATE_FILES='"http://127.0.0.1:"' -DUPDATE_ROOTS='"/dev/null"' -DUPDATE_BY='"http"' -include "$out/inc/test_update_places.h" \
    -I"$here" -I"$out/inc" -I"$root/src" -I"$root/third_party/moonlight-common-c/src" "$here/test_update.c" "$root/src/update.c" "$root/src/assets.c" \
    "$root/src/vpk.c" -lcurl -lcrypto -lz -lpthread -o "$out/test_update"
$cc -I"$here" -I"$root/src" "$here/test_version.c" -o "$out/test_version"
$cc -I"$here" -I"$root/src/input" "$here/test_touch_zones.c" -o "$out/test_touch_zones"
$cc -I"$here" -I"$root/src/gui" "$here/test_cover.c" "$root/src/gui/cover_shape.c" -o "$out/test_cover" -lm
$cc -D__vita__ -I"$here" -I"$out/inc" -I"$root/src" "$here/test_route.c" "$root/src/route.c" -o "$out/test_route"

hb="$root/third_party/h264bitstream"
$cc -w -I"$here" -I"$root/libgamestream" -I"$hb" -I"$root/third_party/moonlight-common-c/src" \
    "$here/test_sps.c" "$root/libgamestream/sps.c" "$hb/h264_stream.c" "$hb/h264_nal.c" "$hb/h264_sei.c" \
    -o "$out/test_sps"

$cc -w -D__vita__ -I"$here" -I"$out/inc" -I"$root/third_party/moonlight-common-c/src" -I"$root/third_party/enet/include" \
    "$here/test_loss.c" -o "$out/test_loss"
mcc="$root/third_party/moonlight-common-c/src"
$cc -w -DHAS_SOCKLEN_T -DLC_POSIX -I"$here" -I"$mcc" -I"$root/third_party/enet/include" "$here/test_rtsp.c" \
    "$mcc/RtspParser.c" "$mcc/Platform.c" "$mcc/PlatformSockets.c" "$mcc/PlatformCrypto.c" \
    "$root"/third_party/enet/*.c -lcrypto -lpthread -o "$out/test_rtsp"
$cc -w -D_GNU_SOURCE -D__vita__ -DHAS_SOCKLEN_T -include "$out/inc/psp2/kernel/threadmgr.h" -I"$here" -I"$out/inc" -I"$mcc" \
    -I"$root/third_party/enet/include" "$here/test_waits.c" "$mcc/Platform.c" "$mcc/LinkedBlockingQueue.c" \
    -lpthread -o "$out/test_waits"
$cc -D__vita__ -I"$here" -I"$out/inc" -I"$root/libgamestream" "$here/test_identity.c" "$root/libgamestream/identity.c" \
    "$root/libgamestream/mkcert.c" -lcrypto -o "$out/test_identity"
$cc -w -fcommon -D__vita__ -I"$here" -I"$out/inc" -I"$root/libgamestream" -I"$root/src" \
    -I"$root/third_party/moonlight-common-c/src" -I"$root/third_party/libuuid/src" "$here/test_pair.c" \
    "$root/libgamestream/client.c" "$root/libgamestream/xml.c" "$root/libgamestream/url.c" \
    "$root/libgamestream/mkcert.c" "$root/libgamestream/identity.c" \
    -lssl -lcrypto -lexpat -o "$out/test_pair"

status=0
for t in test_audio test_latency test_press test_trace test_netind test_adaptive test_misc test_config test_sps test_quickmenu test_log test_ui test_mdns test_splash test_library test_games test_sessions test_conn_test test_wifi_rate test_scan_out test_text_batch test_option_test test_sound_out test_buttons test_safe_file test_input test_connection test_http test_report test_update test_version test_sounds test_touch_zones test_cover test_route test_loss test_rtsp test_waits test_identity test_pair test_video; do
  no_proxy="127.0.0.1" TESTS_DIR="$here" "$out/$t" || status=1
done
python3 "$root/tools/i18n/check.py" || status=1
# Nothing that could tell where or on what someone plays.
python3 "$root/tools/dev/private_check.py" || status=1
# The history of the versions, and the tool that makes the Releases pages from it.
python3 "$root/tools/dev/history.py" --check || status=1
python3 "$root/tools/dev/test_release_pages.py" > "$out/test_release_pages.log" 2>&1 || { cat "$out/test_release_pages.log"; status=1; }
echo "[release pages] $(tail -1 "$out/test_release_pages.log")"
if [ $status -eq 0 ]; then echo "all tests passed"; else echo "SOME TESTS FAILED"; fi
exit $status
