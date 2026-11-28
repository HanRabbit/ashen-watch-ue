#!/bin/bash
# One cooked game/window at a time; all inputs except executable and temporary output are fixtures.
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"; game="${1:?packaged Mac launcher}"; run="${2:?new absolute evidence directory}"
[[ "$run" == /* ]] || exit 2
mkdir "$run"
route="$root/Tools/cinematic_review/run_route.sh"
for s in 720 540; do if [[ $s = 720 ]]; then w=1280; else w=960; fi
  ASH_WIDTH=$w ASH_HEIGHT=$s "$route" "$game" "$run/ui-$s" -AshReviewUI -AshReviewDifficulty -AshFreshFolio
done
"$route" "$game" "$run/old-watch" -AshReviewUI -AshReviewPreserveOath
ASH_VIEWS="$root/Tools/portals_review/views.csv" ASH_GALLERY_CHECKPOINT="$root/Tools/cinematic_review/route-checkpoint.json" "$route" "$game" "$run/gallery" -AshReviewGallery
"$route" "$game" "$run/route" -AshReviewRouteFilm
