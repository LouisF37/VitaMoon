#!/bin/bash
# Renders every screen in the three languages and the two text sizes, and reports text that does not fit.
#   VITASDK=/path/to/vitasdk tools/ui-preview/run.sh [output folder]
set -e
here="$(cd "$(dirname "$0")" && pwd)"
out="${1:-$here/out}"
"$here/build.sh" "$out" > /dev/null
: > "$out/report.txt"
# Text size: Normal everywhere, then Large (PREVIEW_TEXT), to see that it fits.
for size in normal large; do
for lang in en fr es; do
  export PREVIEW_TEXT=$size
  [ $size = normal ] && shots="$out/$lang" || shots="$out/large/$lang"
  mkdir -p "$shots"
  for scenario in splash games games_open games_hidden update pcs sessions sessions_none settings settings_all help start messages messages_start messages_other messages_pairing messages_keyboard first_launch add_pc quickmenu net_warning gamesay messages_silent plain; do
    "$out/preview" "$scenario" "$lang" "$shots" 2>> "$out/report.$lang.tmp" || echo "$size/$lang/$scenario: exit $?" >> "$out/report.txt"
  done
  for state in off none none_off version away away_only at_home no_pc; do
    PREVIEW_STATE=$state "$out/preview" games_states "$lang" "$shots" 2>> "$out/report.$lang.tmp" || echo "$size/$lang/games_states $state: exit $?" >> "$out/report.txt"
  done
  for state in off none no_pc version away_only; do   # the same in the plain layout, over the others' pictures: only the report counts
    mkdir -p "$out/plain"
    PREVIEW_LAYOUT=plain PREVIEW_STATE=$state "$out/preview" games_states "$lang" "$out/plain" 2>> "$out/report.$lang.tmp" || echo "$size/$lang/plain $state: exit $?" >> "$out/report.txt"
  done
  for end in latest offline damaged; do
    PREVIEW_UPDATE=$end "$out/preview" update "$lang" "$shots" 2>> "$out/report.$lang.tmp" || echo "$size/$lang/update $end: exit $?" >> "$out/report.txt"
  done
  sort -u "$out/report.$lang.tmp" | sed "s/^/[$size $lang] /" >> "$out/report.txt"
  rm -f "$out/report.$lang.tmp"
done
done
unset PREVIEW_TEXT
# Journeys: from opening the PC to the end of a game, through the real menus,
# src/connection.c and libgamestream, against an imitation of Sunshine
# (journeys.c, fake_pc.c, fake_http.c). Only failures are written.
mkdir -p "$out/journeys"
for journey in $("$out/preview" journeys en "$out/journeys"); do
  "$out/preview" "$journey" en "$out/journeys" 2> "$out/journeys/$journey.txt" || echo "journeys/$journey: exit $?" >> "$out/report.txt"
  grep -v "^TRUNCATED" "$out/journeys/$journey.txt" >> "$out/report.txt" || true
done

# Covers instead of tiles (PREVIEW_COVERS=1): the selection frame on light and dark covers (French).
mkdir -p "$out/covers"
for scenario in games games_open sessions; do
  PREVIEW_COVERS=1 "$out/preview" "$scenario" fr "$out/covers" 2>/dev/null || echo "covers/$scenario: exit $?" >> "$out/report.txt"
done

# The colour themes, on a few screens (French).
themes="night dawn aurora twilight eclipse"
i=0
for theme in $themes; do
  mkdir -p "$out/themes/$theme"
  for scenario in games settings help quickmenu sky; do
    PREVIEW_THEME=$i "$out/preview" "$scenario" fr "$out/themes/$theme" 2>/dev/null || echo "themes/$theme/$scenario: exit $?" >> "$out/report.txt"
  done
  i=$((i + 1))
done
echo "screens: $out/{en,fr,es}/*.png, $out/covers/*.png, $out/themes/*/*.png; journeys: $(ls "$out/journeys" | wc -l)"
if [ -s "$out/report.txt" ]; then echo "text that does not fit:"; cat "$out/report.txt"; else echo "all text fits"; fi
