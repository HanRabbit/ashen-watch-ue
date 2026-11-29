#!/bin/bash
# Use one immutable signed launcher and fresh, isolated profiles. Do not time gallery captures.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
launcher=${1:?pass an absolute path to the archived launcher}
out=${2:?pass an absolute path to a new run directory}
old=${3:?pass the existing baseline with reference/, run-old/ and scatter.json}
[[ "$out" = /* && "$old" = /* && "$launcher" = /* ]]; mkdir "$out"
for a in reference run-old scatter.json; do test -e "$old/$a" && ln -s "$old/$a" "$out/$a"; done
export ASH_VIEWS="$root/Tools/contact_review/views.csv" ASH_REVIEW_QUALITY=2 ASH_REVIEW_PERCENT=100 ASH_WIDTH=1280 ASH_HEIGHT=720
run() { local slot=$1; shift; bash "$root/Tools/cinematic_review/run_route.sh" "$launcher" "$out/$slot" "$@"; }
# Invoke the shipping opt-in file, not a hidden custom CVar recipe.
[[ "$(basename "$launcher")" = Play-GlobalLumen.command ]]
run film -AshReviewGallery
run profile-rt -AshReviewGallery -AshReviewGPUProfile
ASH_REVIEW_RT=off run software -AshReviewGallery -AshReviewGPUProfile
ASH_REVIEW_QUALITY=1 run high -AshReviewGallery -AshReviewGPUProfile
ASH_ROUTE_SHOTS=0 run run-new
python3 "$root/Tools/cinematic_review/check_package.py" "$out/run-new/game.log"
ASH_ROUTE_CHECKPOINT="$root/Tools/relief_review/second-dusk.json" run second-watch -AshReviewRelief
python3 "$root/Tools/relief_review/check_run.py" "$out/second-watch"
