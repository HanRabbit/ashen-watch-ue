#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/Tools/camera_probe/build"
mkdir -p "$OUT"
CXX="${CXX:-clang++}"
"$CXX" -std=c++20 -O2 -DNDEBUG -DASHEN_COLLISION_STANDALONE \
  -I"$ROOT/Source/AshenSim/Public" -I"$ROOT/Source/AshenSim/Private" \
  "$ROOT/Tools/camera_probe/camera_probe.cpp" \
  "$ROOT/Source/AshenSim/Private/AshCollision.cpp" \
  -o "$OUT/camera_probe"
"$OUT/camera_probe" | tee "$ROOT/Tools/camera_probe/results.txt"
