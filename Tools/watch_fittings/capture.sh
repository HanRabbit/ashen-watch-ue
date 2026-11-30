#!/bin/bash
# Camera-only pass with a private profile; never start or overwrite a player's save.
set -eu
cd "$(dirname "$0")/../.."; d=${1:?new absolute directory}; [[ "$d" = /* && ! -e "$d" ]]; mkdir "$d" "$d/profile"
cp "${ASH_SHOTS_CSV:-Tools/watch_fittings/shots.csv}" "$d/shots.csv"; printf '[AshenWatch.User]\nQuality=2\nSceneSampling=1\n' > "$d/profile/preferences.ini"
e=${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}; "$e/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PWD/AshenWatch.uproject" /Game/Maps/ThreePlayable -game -windowed -ResX=1280 -ResY=720 -ForceRes -unattended -nosound -novsync -NoLiveCoding -NoAssetRegistryCacheWrite -UseFixedTimeStep -FPS=30 -AshReviewGallery -AshShowcaseTake -AshIsolatedTest "-AshCineReview=$d" "-AshProfile=$d/profile" -seconds=70 -stdout -FullStdOutLogOutput '-ExecCmds=r.VSync 0,r.ScreenPercentage 100,t.MaxFPS 0' > "$d/game.log" 2>&1
grep '^PASS ' "$d/result.txt"
