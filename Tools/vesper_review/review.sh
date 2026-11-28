#!/bin/bash
# Usage: bash review.sh ABS_LAUNCHER ABS_FRESH_OUT {hands|live|day|night|low-night}
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"; cd "$root"; launch=$1; out=$2; mode=$3
export ASH_REVIEW_QUALITY=2; args=(); case "$mode" in
 hands) args=(-AshReviewShades -AshReviewGreyFlight -AshReviewGreyHands);;
 live) args=(-AshReviewLiveShades);export ASH_ROUTE_CHECKPOINT="$root/Tools/two_shades/live-checkpoint.json";;
 day) args=(-AshReviewGallery);export ASH_VIEWS="$root/Tools/vesper_review/views.csv";;
 night|low-night) if [ "$mode" = 'low-night' ]; then export ASH_REVIEW_QUALITY=0; fi
  fixture="$(dirname "$out")/gallery-inputs";python3 Tools/vesper_review/gallery.py "$fixture";export ASH_VIEWS="$fixture/dusk-to-night.csv" ASH_GALLERY_CHECKPOINT="$fixture/hearth-checkpoint.json";args=(-AshReviewGallery);;
 *) echo 'unknown study' >&2; exit 2;; esac
bash Tools/cinematic_review/run_route.sh "$launch" "$out" "${args[@]}"
python3 Tools/cinematic_review/check_package.py "$out/game.log"; grep -q 'ASH_TRIPO_SHADE grey SK_TripoGreyHands bones=61' "$out/game.log"; grep -q 'ASH_TRIPO_SHADE black tripo-ash-wraith bones=41' "$out/game.log"
