#!/bin/bash
# Replay one frozen build. Route samples run in real time, without screenshots.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd); cd "$root"
launcher=${1:?absolute path to archived default launcher}; out=${2:?absolute evidence directory}
[[ "$launcher" == /* && "$out" == /* && -x "$launcher" && -d "$out" ]]
route=Tools/cinematic_review/run_route.sh
for run in on-a off-a off-b on-b 1080 1080-off 1080-b 1080-c; do
    dust=default; width=1280; height=720
    case $run in off-*) dust=off ;; 1080-off) width=1920; height=1080; dust=off ;; 1080*) width=1920; height=1080 ;; esac
    ASH_REVIEW_QUALITY=2 ASH_ROUTE_SHOTS=0 ASH_REVIEW_DUST=$dust ASH_WIDTH=$width ASH_HEIGHT=$height \
        bash "$route" "$launcher" "$out/new-$run"
done
bash Tools/ash_motion_finish/study.sh "$launcher" "$out/new-lit"
ASH_REVIEW_QUALITY=2 ASH_ROUTE_SHOTS=0 bash "$route" "$(dirname "$launcher")/Play-GlobalLumen.command" "$out/global"
mkdir -p "$out/final"
bash Tools/chapel_ash/review.sh "$launcher" "$out/final"
for variant in on off; do
    args=(-AshReviewGallery -UseFixedTimeStep -FPS=30)
    [[ "$variant" == off ]] && args+=(-AshNoThresholdCraft)
    ASH_VIEWS="$root/Tools/threshold_craft/review.csv" ASH_REVIEW_QUALITY=2 \
        bash "$route" "$launcher" "$out/final/craft-$variant" "${args[@]}"
done
