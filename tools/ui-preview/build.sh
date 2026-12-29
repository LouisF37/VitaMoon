#!/bin/bash
# Builds the UI preview (a PC program that renders the menus to PNG files).
# Needs: gcc, cairo and freetype development files, and VITASDK for the headers.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
out="${1:-$here/out}"
: "${VITASDK:?set VITASDK to the Vita SDK folder (headers only are used)}"
mkdir -p "$out/inc"
# Only the Vita-specific headers: the SDK's C library headers must not shadow the PC's.
for d in psp2 psp2common vitasdk; do ln -sfn "$VITASDK/arm-vita-eabi/include/$d" "$out/inc/$d"; done
ln -sfn "$VITASDK/arm-vita-eabi/include/vita2d.h" "$out/inc/vita2d.h"

srcs="$here/fake_vita2d.c $here/preview_sys.c $here/preview_main.c $here/fake_pc.c $here/fake_http.c $here/journeys.c
  $root/src/connection.c $root/libgamestream/xml.c $root/libgamestream/mkcert.c $root/libgamestream/identity.c $root/libgamestream/url.c
  $root/src/gui/guilib.c $root/src/gui/theme.c $root/src/gui/cover_shape.c $root/src/gui/kit.c $root/src/gui/say.c
  $root/src/gui/shell.c $root/src/gui/games.c $root/src/gui/sec_games.c $root/src/gui/pcs.c $root/src/gui/sec_sessions.c
  $root/src/gui/settings.c $root/src/gui/sec_help.c $root/src/gui/play.c $root/src/gui/add_pc.c $root/src/gui/quickmenu.c
  $root/src/gui/netwarn.c $root/src/gui/gamesay.c $root/src/gui/buttons_sheet.c $root/src/assets.c $root/src/gui/splash.c $root/src/gui/report_screen.c $root/src/gui/update_screen.c $root/src/safe_file.c $root/src/sessions.c $root/third_party/qrcodegen/qrcodegen.c
  $root/src/i18n.c $root/src/config.c $root/src/route.c $root/src/wifi_rate.c $root/src/option_test.c $root/third_party/inih/ini.c"
# PREVIEW_SANITIZE=1 builds with AddressSanitizer and UBSan: every scenario then
# also checks the menus for memory errors and undefined behaviour (shifts
# excepted: vita2d's RGBA8 macro shifts a signed int by 24).
san=""
[ -n "$PREVIEW_SANITIZE" ] && san="-fsanitize=address,undefined -fno-sanitize=shift -fno-omit-frame-pointer -fno-sanitize-recover=undefined"
# The version shown in the screens comes from CMakeLists.txt.
version=$(python3 "$root/tools/dev/history.py" --tag 2>/dev/null || echo "v-preview")
# Threads run at once, when they are started: a preview always plays the same.
threads="-Dpthread_create=preview_thread_create -Dpthread_join=preview_thread_join"
flags="-std=gnu99 -O1 -g -w $threads -fcommon $san -D__vita__ -DUI_PREVIEW"
# libgamestream's client.c is the real one, over fake_http.c; only its pairing
# is replaced (fake_pc.c), so its own is renamed.
gcc $flags -Dgs_pair=gs_pair_real -I"$here" -I"$out/inc" -I"$root/src" -I"$root/libgamestream" \
  -I"$root/third_party/moonlight-common-c/src" -I"$root/third_party/libuuid/src" \
  -c "$root/libgamestream/client.c" -o "$out/client.o"
gcc $flags -DVERSION_MAJOR=1 -DVERSION_MINOR=0 -DVERSION_PATCH=0 -DVERSION_TEXT=\"$version\" -DBUILD_ID=\"preview\" -DAPP_TITLE_ID=\"VMOON0001\" \
  -DASSET_PREFIX="\"$root/assets/\"" \
  -I"$here" -I"$out/inc" -I"$root/src" -I"$root/src/gui" -I"$root/libgamestream" -I"$root/third_party/inih" \
  -I"$root/third_party/moonlight-common-c/src" -I"$root/third_party/libuuid/src" -I"$root/third_party/libvita2d" -I"$root/third_party/mdnsniff" -I"$root/third_party/qrcodegen" \
  $(pkg-config --cflags cairo freetype2) \
  $srcs "$out/client.o" -o "$out/preview" \
  $(pkg-config --libs cairo freetype2) -lssl -lcrypto -lexpat -lm
echo "built $out/preview"
