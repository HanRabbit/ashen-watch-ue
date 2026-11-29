#!/bin/bash
# Repeat one world-space view, independent of gameplay time; sample only settled unscreenshot frames.
set -eu
cd "$(dirname "$0")/../.."; game=$1; out=$2; mkdir "$out"
for name in cellar-stair west-light; do
    csv="$out/$name.csv"
    for i in 1 2 3; do sed -n "s/^$name,/$name-$i,/p" Tools/vigil_interiors/views.csv; done > "$csv"
    for variant in on-a off-a off-b on-b; do
        args=(-AshReviewGallery -AshReviewMemory); [[ $variant == off-* ]] && args+=(-AshReviewNoWindowAir)
        ASH_VIEWS="$csv" ASH_REVIEW_QUALITY=2 bash Tools/cinematic_review/run_route.sh "$game" "$out/$name-$variant" "${args[@]}"
    done
done
