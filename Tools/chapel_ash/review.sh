#!/bin/bash
# Review an immutable cooked launcher; each run owns a temporary save and the GPU in turn.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd); cd "$root"
launcher=${1:?absolute packaged launcher}; out=${2:?new or existing absolute output with fresh capture subfolders}
route=Tools/cinematic_review/run_route.sh
for variant in day-on day-off; do
  dust=default; [[ "$variant" == day-off ]] && dust=off
  ASH_GALLERY_SKY=midday ASH_REVIEW_QUALITY=2 ASH_REVIEW_DUST=$dust \
    ASH_VIEWS="$root/Tools/daylight_review/scattering.csv" ASH_GALLERY_CHECKPOINT="$root/Tools/cinematic_review/route-checkpoint.json" \
    bash "$route" "$launcher" "$out/$variant" -AshReviewGallery -UseFixedTimeStep -FPS=30
  python3 Tools/cinematic_review/check_package.py "$out/$variant/game.log"
done
grep -q 'ASH_SUSPENDED_DUST static_media=0 flake_quads=0 reuse=apertures_and_arcade' "$out/day-on/game.log"
grep -q 'VolumetricFog=1' "$out/day-on/renderer.txt"
bash "$route" "$launcher" "$out/grey-after" -AshReviewShades
grep -q 'ASH_GREY_CLOTH M_TripoGreyGraphite' "$out/grey-after/game.log"
grep -q 'ASH_GREY_DUST media=1 ambient_cards=0 lobes=2' "$out/grey-after/game.log"
# The frozen portal reference uses a fresh morning watch, not the resumed midday fixture.
ASH_VIEWS="$root/Tools/chapel_ash/views.csv" ASH_REVIEW_QUALITY=2 bash "$route" "$launcher" "$out/entry-after" -AshReviewGallery
ASH_ROUTE_CHECKPOINT="$root/Tools/two_shades/live-checkpoint.json" bash "$route" "$launcher" "$out/live" -AshReviewLiveShades
ASH_ROUTE_SHOTS=0 bash "$route" "$launcher" "$out/walk"
python3 Tools/cinematic_review/check_package.py "$out/walk/game.log"
