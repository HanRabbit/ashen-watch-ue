#!/bin/bash
# Capture the tutorial's real morning or the director's stable daytime plateau. Never edits saves.
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"; cd "$root"
launcher="${1:?full path to packaged launcher}"; out="${2:?fresh absolute output}"; mode="${3:-morning}"
case "$mode" in morning) export ASH_GALLERY_SKY=game;; midday) export ASH_GALLERY_SKY=midday;; *) exit 2;; esac
export ASH_REVIEW_QUALITY=2 ASH_REVIEW_PERCENT=100 ASH_VIEWS="$root/Tools/clerestory_review/views.csv"
bash Tools/cinematic_review/run_route.sh "$launcher" "$out" -AshReviewGallery
python3 Tools/cinematic_review/check_package.py "$out/game.log"
