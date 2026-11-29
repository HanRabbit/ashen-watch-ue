#!/bin/bash
# Real-time Metal samples; never measure a screenshot or use the fixed-timestep animation stage for timings.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd); cd "$root"
launcher=${1:?absolute archive launcher}; out=${2:?fresh output prefix with existing parent}
route="$root/Tools/cinematic_review/run_route.sh"
# Start the normal driver with its 160-frame CSV capture. Repeat one transform so the camera
# cannot cut to a different composition mid-capture. Use middle samples after initial settling.
for view in gate-backlit west-air; do
  fixture="$out-$view.csv"
  for i in 1 2 3; do sed -n "s/^$view,/$view-$i,/p" Tools/daylight_review/scattering.csv; done > "$fixture"
  ASH_VIEWS="$fixture" ASH_REVIEW_QUALITY=2 ASH_GALLERY_CHECKPOINT="$root/Tools/cinematic_review/route-checkpoint.json" \
    ASH_GALLERY_SKY=midday bash "$route" "$launcher" "$out-$view" -AshReviewGallery -AshReviewMemory
  test -s "$out-$view/geometry-residency.csv"
done
