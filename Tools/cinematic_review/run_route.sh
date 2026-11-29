#!/bin/bash
# Usage: run_route.sh /abs/path/to/Play-ThreePlayable.command /abs/path/to/fresh-output [extra game args]
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
game="${1:?packaged game launcher required}"; out="${2:?new output directory required}"; shift 2
case "$out" in /*) ;; *) echo 'output must be absolute' >&2; exit 2;; esac
mkdir "$out"
app="$(dirname "$game")/AshenWatch.app"; bundle=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$app/Contents/Info.plist")
# The capture must stay paired with one immutable cook, even when several candidates are archived in a day.
python3 "$here/archive_identity.py" "$app" > "$out/archive-identity.json"
# UAT signs the Mac app with App Sandbox. Store the scratch profile/screenshots in
# its writable container, not beside the .uproject or in the player's save folder.
base="$HOME/Library/Containers/$bundle/Data/Library/Caches/AshRouteReview"; mkdir -p "$base"
scratch=$(mktemp -d "$base/run-XXXXXXXX"); mkdir "$scratch/profile";
case " $* " in *" -AshReviewGallery "*) cp "${ASH_VIEWS:-$here/views.csv}" "$scratch/views.csv"
    # Optional real dusk save for a repeatable lamp-to-wall distance in both packaged builds.
    if [[ -n "${ASH_GALLERY_CHECKPOINT:-}" ]]; then cp "$ASH_GALLERY_CHECKPOINT" "$scratch/profile/checkpoint.json"; fi ;;
*" -AshFreshFolio "*) ;;
*) cp "${ASH_ROUTE_CHECKPOINT:-$here/route-checkpoint.json}" "$scratch/profile/checkpoint.json" ;; esac
# Menu-equivalent tier, persisted only in the temporary profile (leave normal preferences untouched).
case "${ASH_REVIEW_QUALITY:-default}" in default) ;; 0|1|2) printf '[AshenWatch.User]\nQuality=%s\n' "$ASH_REVIEW_QUALITY" > "$scratch/profile/preferences.ini";; *) echo 'invalid quality tier' >&2; exit 2;; esac
case "${ASH_REVIEW_SAMPLING:-tier}" in tier) ;; 100|83|75)
 case "$ASH_REVIEW_SAMPLING" in 100) n=1;; 83) n=2;; 75) n=3;; esac
 test -f "$scratch/profile/preferences.ini" || printf '[AshenWatch.User]\n' > "$scratch/profile/preferences.ini"
 printf 'SceneSampling=%s\n' "$n" >> "$scratch/profile/preferences.ini";; *) echo 'invalid sampling preference' >&2;exit 2;; esac
trap 'cp -R "$scratch/." "$out/"; rm -rf "$scratch"' EXIT
case "${ASH_REVIEW_PERCENT:-100}" in profile|67|75|83|100) ;; *) echo 'unsupported screen percentage' >&2; exit 2;; esac
cmds="t.MaxFPS 0,r.VSync 0"
if [[ "${ASH_REVIEW_PERCENT:-100}" != profile ]]; then cmds+=",r.ScreenPercentage ${ASH_REVIEW_PERCENT:-100}"; fi
# Keep the window reservoirs, incident light, exposure and quality identical for dust A/Bs.
case "${ASH_REVIEW_DUST:-default}" in default) ;; off) cmds+=',ash.AshFall.Scale 0';; *) echo 'ASH_REVIEW_DUST must be default or off' >&2; exit 2;; esac
case "${ASH_REVIEW_RT:-default}" in default) ;; on) cmds+=',r.RayTracing.Enable 1';; off) cmds+=',r.RayTracing.Enable 0';; *) echo 'ASH_REVIEW_RT must be default, on or off' >&2; exit 2;; esac
case "${ASH_REVIEW_PINNED_LODS:-default}" in default) ;; 0|1) cmds+=",r.RayTracing.NumAlwaysResidentLODs $ASH_REVIEW_PINNED_LODS";; *) echo 'ASH_REVIEW_PINNED_LODS must be default, 0 or 1' >&2; exit 2;; esac
case "${ASH_REVIEW_GI:-project}" in
 project) ;;
 software-lumen) cmds+=',r.Lumen.HardwareRayTracing 0';;
 no-reflection-rays) cmds+=',r.Lumen.Reflections.HardwareRayTracing 0';;
 probes) cmds+=',r.Lumen.ScreenProbeGather.HardwareRayTracing 1';;
 indirect) cmds+=',r.Lumen.ScreenProbeGather.HardwareRayTracing 1,r.Lumen.RadianceCache.HardwareRayTracing 1,r.LumenScene.Radiosity.HardwareRayTracing 1';;
 *) echo 'ASH_REVIEW_GI invalid renderer QA recipe' >&2; exit 2;;
esac
# Fix the *lighting director's* day key for A/B in a gallery without advancing the
# simulation or touching a save. The screenshot log must confirm the live director received it.
case "${ASH_GALLERY_SKY:-game}" in
 game) ;;
 midday|dusk|night) [[ " $* " == *" -AshReviewGallery "* ]] || { echo 'lighting override requires gallery' >&2; exit 2; }
    case "$ASH_GALLERY_SKY" in midday) phase='Day 180';; dusk) phase='Dusk 40';; night) phase='Night 60';; esac
    cmds+=",ke AshAtmosphereDirector SetManualPhase $phase 0";;
 *) echo 'invalid gallery sky key' >&2; exit 2;;
esac
film_args=(-NoSplash); max_seconds=120
case "${ASH_ROUTE_SHOTS:-1}" in 1) film_args+=(-AshReviewShots);; 0) ;; *) echo 'ASH_ROUTE_SHOTS must be 0/1' >&2; exit 2;; esac
case " $* " in *" -AshReviewRelief "*) max_seconds=280;; *" -AshReviewShades "*|*" -AshReviewLiveShades "*) film_args+=(-UseFixedTimeStep -FPS=30); max_seconds=200;; *" -AshReviewRouteFilm "*) film_args+=(-UseFixedTimeStep -FPS=30); max_seconds=300;; *" -AshReviewGallery "*) max_seconds=210;; esac
case " $* " in
 *" -AshReviewSound "*) film_args+=(-EnableSound '-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0');;
 *) film_args+=(-nosound);;
esac
"$game" "${film_args[@]}" -windowed "-ResX=${ASH_WIDTH:-1280}" "-ResY=${ASH_HEIGHT:-720}" -ForceRes -unattended -novsync -AshIsolatedTest "-AshCineReview=$scratch" "-AshProfile=$scratch/profile" "-seconds=$max_seconds" -stdout -FullStdOutLogOutput "-ExecCmds=$cmds" "$@" >"$out/game.log" 2>&1 || { tail -30 "$out/game.log"; exit 1; }
python3 "$here/archive_identity.py" "$app" | cmp -s - "$out/archive-identity.json" || { echo 'archive changed while running' >&2; exit 1; }
if [[ "${ASH_GALLERY_SKY:-game}" != game ]]; then grep -F "Called 'SetManualPhase $phase 0'" "$out/game.log" | grep -Fq '(1 succeeded)' || { echo 'no live director acknowledged the gallery sky key' >&2; exit 1; }; fi
test -f "$scratch/result.txt" && cat "$scratch/result.txt" && grep -q '^PASS ' "$scratch/result.txt"
