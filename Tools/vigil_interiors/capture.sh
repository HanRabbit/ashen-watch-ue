#!/bin/bash
# Fresh evidence dir; old references are the seven fixed views and the two 241-frame stages.
set -eu
cd "$(dirname "$0")/../.."; proof=$1; game=$2; mkdir "$proof/final"; route=Tools/cinematic_review/run_route.sh
for mode in after no-air; do
    args=(-AshReviewGallery); [[ $mode == no-air ]] && args+=(-AshReviewNoWindowAir)
    ASH_REVIEW_QUALITY=2 ASH_VIEWS="$PWD/Tools/vigil_interiors/views.csv" bash "$route" "$game" "$proof/final/$mode" "${args[@]}"
    python3 Tools/cinematic_review/check_package.py "$proof/final/$mode/game.log"
done
for role in GreyFlight BlackPatrol; do
    ASH_REVIEW_QUALITY=2 bash "$route" "$game" "$proof/final/$role" -AshReviewShades "-AshReview$role"
done
ASH_ROUTE_CHECKPOINT="$PWD/Tools/two_shades/live-checkpoint.json" ASH_REVIEW_QUALITY=2 bash "$route" "$game" "$proof/final/live" -AshReviewLiveShades
ASH_REVIEW_QUALITY=2 ASH_ROUTE_SHOTS=0 bash "$route" "$game" "$proof/final/route"
python3 Tools/cinematic_review/check_package.py "$proof/final/route/game.log"
