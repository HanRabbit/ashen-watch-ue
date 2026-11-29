#!/bin/bash
# A signed immutable package; one fresh profile per launch. Never touch a player's save.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd); game=${1:?absolute packaged launcher}; out=${2:?new absolute evidence folder}
[[ "$game" = /* && "$out" = /* ]]; cd "$root"; mkdir "$out"
gallery=Tools/cinematic_review/run_route.sh; here="$root/Tools/courtyard_touchup"
for flag in default off; do
  ASH_GALLERY_SKY=midday ASH_VIEWS="$here/court.csv" ASH_REVIEW_DUST=$flag "$gallery" "$game" "$out/air-$flag" -AshReviewGallery
done
ASH_GALLERY_SKY=night ASH_VIEWS="$here/night.csv" "$gallery" "$game" "$out/night" -AshReviewGallery
for flag in default off; do
  ASH_REVIEW_QUALITY=0 ASH_REVIEW_DUST=$flag ASH_GALLERY_SKY=night ASH_VIEWS="$here/court.csv" "$gallery" "$game" "$out/night-low-$flag" -AshReviewGallery
done
ASH_ROUTE_CHECKPOINT="$root/Tools/relief_review/second-dusk.json" "$gallery" "$game" "$out/route" -AshReviewRelief
python3 Tools/relief_review/check_run.py "$out/route"
grep -q 'ASH_PEAL_SWEEP installed=1' "$out/route/game.log"
"$gallery" "$game" "$out/stairs" -AshReviewStairs
for log in "$out"/*/game.log; do
  if grep -E 'Failed to compile Material|Failed to find object.*(MorningBell|AirVeil|AshYardMud)' "$log"; then exit 1; fi
done
