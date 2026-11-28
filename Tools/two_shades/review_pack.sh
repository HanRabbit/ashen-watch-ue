#!/bin/bash
# Run serially: all five shots must come from the same immutable package, never from editor preview.
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"; cd "$root"; game="${1:?packaged launcher}"; out="${2:?new absolute output directory}"; mkdir "$out"
route="$root/Tools/cinematic_review/run_route.sh"; art="$root/Tools/two_shades"
bash "$route" "$game" "$out/stage" -AshReviewShades
ASH_ROUTE_CHECKPOINT="$art/live-checkpoint.json" bash "$route" "$game" "$out/encounter" -AshReviewLiveShades
ASH_ROUTE_CHECKPOINT="$art/notice-checkpoint.json" bash "$route" "$game" "$out/board" -AshReviewBoard
ASH_WIDTH=960 ASH_HEIGHT=540 ASH_ROUTE_CHECKPOINT="$art/notice-checkpoint.json" bash "$route" "$game" "$out/board-540" -AshReviewBoard
ASH_VIEWS="$art/notice-views.csv" bash "$route" "$game" "$out/wall" -AshReviewGallery
for d in "$out"/*; do cmp -s "$out/stage/archive-identity.json" "$d/archive-identity.json"; python3 Tools/cinematic_review/check_package.py "$d/game.log"; done
