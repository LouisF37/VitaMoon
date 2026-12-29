#!/bin/bash
# Renders the screens shown in the README and the guides into docs/screenshots (English) and
# docs/screenshots/fr (French), with sample data and covers drawn for the occasion. Needs ImageMagick.
#   VITASDK=/path/to/vitasdk tools/ui-preview/screenshots.sh
set -e
here="$(cd "$(dirname "$0")" && pwd)"
docs="$(cd "$here/../../docs/screenshots" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
"$here/build.sh" "$work" > /dev/null
export PREVIEW_COVERS=1
shots="games:games_1_continue games:games_5_options:game-options pcs:pc_2_online:pc sessions:sessions_4_weak_signal:sessions
settings:settings_4_picture:settings quickmenu:ingame_1_menu:in-game-menu start:start_4:start add_pc:add_6_good:connection-test
sessions:sessions_9_report:report update:update_3_offered:update
plain:plain_1_games:plain-games plain:plain_7_sessions_bad:plain-sessions"
for lang in en fr; do
  to="$docs"; [ $lang = fr ] && to="$docs/fr"
  mkdir -p "$work/$lang"
  for shot in $shots; do
    IFS=: read -r scenario picture name <<< "$shot"
    [ -f "$work/$lang/$picture.png" ] || "$work/preview" "$scenario" $lang "$work/$lang" > /dev/null 2>&1
    cp "$work/$lang/$picture.png" "$to/${name:-games}.png"
  done
done
i=0
for theme in eclipse:4 night:0 dawn:1 aurora:2 twilight:3; do
  mkdir -p "$work/themes/$i"
  PREVIEW_THEME=${theme#*:} "$work/preview" games en "$work/themes/$i" > /dev/null 2>&1
  i=$((i + 1))
done
montage "$work"/themes/{0,1,2,3,4}/games_1_continue.png -tile 5x1 -background none -geometry 480x272+6+0 "$work/themes.png"
convert "$work/themes.png" -crop 2448x272+6+0 +repage -strip -depth 8 "$docs/themes.png"
echo "docs/screenshots: $(ls "$docs"/*.png "$docs"/fr/*.png | wc -l) pictures"
