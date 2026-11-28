#!/bin/bash
# One fresh archive at a time. Normal same-map input and a new isolated profile for each process.
# Usage: run_release_mac.sh <absolute-output-directory> {art|route|forest|perf|all}
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; root="$(cd "$here/../.." && pwd)"; out="${1:?output directory required}"
case "$out" in /*) ;; *) echo 'absolute output required' >&2; exit 2;; esac
mkdir -p "$out"; game="$root/Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command"; T="$here/run_route.sh"
art() {
 "$T" "$game" "$out/gallery" -AshReviewGallery
 ASH_VIEWS="$here/additional-views.csv" "$T" "$game" "$out/extra" -AshReviewGallery
 ASH_VIEWS="$here/lamp-views.csv" "$T" "$game" "$out/candle-on" -AshReviewGallery -AshReviewGPUProfile
 ASH_VIEWS="$here/lamp-views.csv" ASH_REVIEW_RT=off "$T" "$game" "$out/candle-off" -AshReviewGallery -AshReviewGPUProfile
}
route() {
 ASH_REVIEW_PERCENT=profile "$T" "$game" "$out/sampling-menu" -AshReviewSamplingMenu
 ASH_REVIEW_RT=off "$T" "$game" "$out/match-software"
 "$T" "$game" "$out/stairs" -AshReviewStairs
 "$T" "$game" "$out/player-film" -AshReviewRouteFilm
}
forest() {
 ASH_VIEWS="$here/forest-views.csv" "$T" "$game" "$out/fir-legacy" -AshReviewGallery -AshReviewLegacyForest
 ASH_VIEWS="$here/forest-views.csv" "$T" "$game" "$out/fir-current" -AshReviewGallery
}
perf() {
 # Repeat in reverse order. Apply the exact persisted menu sampling choice, not a console override.
 for run in 720-cinema-a 1080-100-a 1080-83-a 1080-75-a 1080-75-b 1080-83-b 1080-100-b 720-cinema-b; do
   if [[ "$run" == 720-* ]]; then w=1280; h=720;p=100;else w=1920;h=1080;p=$(echo "$run"|cut -d- -f2);fi
   ASH_WIDTH="$w" ASH_HEIGHT="$h" ASH_REVIEW_PERCENT=profile ASH_REVIEW_SAMPLING="$p" ASH_ROUTE_SHOTS=0 "$T" "$game" "$out/t-$run"
 done
}
case "${2:?stage required}" in art) art;;route) route;;forest) forest;;perf) perf;;all) art;route;forest;perf;;*)exit 2;;esac
