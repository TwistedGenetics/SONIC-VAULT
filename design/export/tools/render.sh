#!/usr/bin/env bash
# Renders every mockup page (NN-*.html) to png/NN-*.png: 1600 x 1000 CSS pixels at 2x (3200 x 2000), with
# headless Chrome, and checks that no visible text is smaller than 14 px (the page reports its smallest
# text size when opened with ?check=1).
#   design/export/tools/render.sh [page-prefix ...]
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
chrome="${CHROME:-google-chrome}"
status=0
for page in "$here"/[0-9][0-9]-*.html; do
  name="$(basename "$page" .html)"
  if [ "$#" -gt 0 ]; then match=0; for p in "$@"; do [[ "$name" == "$p"* ]] && match=1; done; [ "$match" = 1 ] || continue; fi
  "$chrome" --headless=new --no-sandbox --disable-gpu --hide-scrollbars --window-size=1600,1000 --force-device-scale-factor=2 \
    --virtual-time-budget=4000 --screenshot="$here/png/$name.png" "file://$page" >/dev/null 2>&1
  dom="$("$chrome" --headless=new --no-sandbox --disable-gpu --window-size=1600,1000 --virtual-time-budget=4000 --dump-dom "file://$page?check=1" 2>/dev/null)"
  min="$(printf '%s' "$dom" | grep -o 'data-min-font="[0-9.]*"' | head -1 | sed 's/.*="\(.*\)"/\1/')"
  small="$(printf '%s' "$dom" | grep -o 'data-small="[^"]*"' | head -1 | sed 's/data-small="\(.*\)"/\1/')"
  if [ -z "$min" ]; then echo "$name: ERROR: no text-size result"; status=1
  elif [ -n "$small" ]; then echo "$name: FAIL: text below 14 px: $small"; status=1
  else echo "$name: rendered png/$name.png; smallest text ${min} px"; fi
done
exit $status
