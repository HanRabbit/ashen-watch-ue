#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
CXX=${CXX:-clang++}
OUT=${TMPDIR:-/tmp}/ashen-ghost-parity
mkdir -p "$OUT"
cd "$ROOT"
node Tools/sim/export-ghost-data.mjs --check
"$CXX" -std=c++20 -Wall -Wextra -Werror \
  -I Tools/sim/ghost_standalone -I Source/AshenSim/Public -I Source/AshenSim/Private \
  -c Source/AshenSim/Private/AshRun.cpp -o "$OUT/AshRun.o"
"$CXX" -std=c++20 -DWITH_DEV_AUTOMATION_TESTS=1 -Wall -Wextra -Werror \
  -I Tools/sim/ghost_standalone -I Source/AshenSim/Public -I Source/AshenSim/Private \
  -c Source/AshenWatchTests/Private/AshGhostTests.cpp -o "$OUT/AshGhostTests.o"
"$CXX" -std=c++20 -DWITH_DEV_AUTOMATION_TESTS=1 -Wall -Wextra -Werror \
  -I Tools/sim/ghost_standalone -I Source/AshenSim/Public -I Source/AshenSim/Private \
  -c Source/AshenWatchTests/Private/AshNavTests.cpp -o "$OUT/AshNavTests.o"
"$CXX" -std=c++20 -O2 -Wall -Wextra -Werror \
  -I Tools/sim/ghost_standalone -I Source/AshenSim/Public -I Source/AshenSim/Private \
  Tools/sim/ghost_standalone/ghost-parity-harness.cpp \
  Source/AshenSim/Private/AshCollision.cpp \
  Source/AshenSim/Private/AshLevel.cpp \
  Source/AshenSim/Private/AshNav.cpp \
  Source/AshenSim/Private/AshGhost.cpp \
  -o "$OUT/ghost-parity-harness"
"$OUT/ghost-parity-harness"
