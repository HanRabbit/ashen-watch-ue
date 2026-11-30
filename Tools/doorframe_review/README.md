# Door surround finish (ThreePlayable)

Run this **after** the visible Nanite split, material passes and whole-triangle ownership trim when rebuilding scene art. The checked-in Architecture and Landmarks render meshes already include the repair. This is an offline mesh edit: nothing runs in a shipping frame. It does not modify the separate scene collision, door leaves, gameplay or materials.

The two world-space boxes in `plan.py` are expressed in the baked scene meshes' local UE centimetres (their origins coincide). The planner looks for same-facing axis-aligned opaque surfaces. It rejects a shared edge, a face separation above 0.001 cm, and overlapping areas at or below 0.01 cm². The floor finish takes precedence, then the landmark door surround, then the architectural backing. Only the overlapping portion **inside** the box is subtracted; the source triangle supplies all new UV and shading attributes. Keep reverse-facing closures and the original areas outside the box. The plan is bound to the geometry signatures of **all three** input assets, including the read-only floor. It must be regenerated after reimport or mesh compaction.

## Fresh audit (no writes to assets)

From the UE project root with a built AshenWatchEditor target, set `CMD` to your UnrealEditor-Cmd executable. Use an independent process without an editor modifying the same assets. Python needs NumPy and Shapely 2.1+ with GEOS 3.10+.

```sh
P="$PWD/AshenWatch.uproject"; R="$(mktemp -d "$PWD/Saved/DoorframeAudit-XXXXXX")"
ue() { "$CMD" "$P" -run=AshSurfaceOwnership -unattended -NullRHI -nosound -NoLiveCoding -NoAssetRegistryCacheWrite "$@"; }
ue "-SurfaceDir=$R/current"
python3 Tools/doorframe_review/plan.py "$R/current" "$R/plan" --expect-clean
```

`--expect-clean` returns nonzero on a new overlap. To fix a newly imported scene, review `plan/report.json` and the affected region and materials first. With backed-up assets and no other writer:

```sh
ue -PortalPatch "-SurfaceDir=$R/plan"
ue "-SurfaceDir=$R/reloaded"
python3 Tools/doorframe_review/plan.py "$R/reloaded" "$R/check" --expect-clean
python3 Tools/doorframe_review/verify_readback.py "$R/current" "$R/reloaded" "$R/plan" "$R/readback.json"
```

The last check verifies every uncut triangle's positions, corner order and material slot byte-for-byte (IDs can be compacted); then matches every replacement to the intended source-space fragment. It does **not** treat a renderer luminance change as evidence of geometric overlap.

## Recreate the camera comparison

On Mac, run the following against each asset revision in turn with a **new** output directory each time. Never swap an asset while a capture is running. Use the same executable, settings and shot order for both passes.

```sh
ASH_SHOTS_CSV="$PWD/Tools/doorframe_review/shots.csv" Tools/watch_fittings/capture.sh "$R/wideBefore"
ASH_SHOTS_CSV="$PWD/Tools/doorframe_review/details.csv" Tools/watch_fittings/capture.sh "$R/detailBefore"
# ... apply the reviewed patch; repeat both commands with wideAfter and detailAfter ...
python3 Tools/doorframe_review/film.py "$R/detailBefore" "$R/detailAfter" "$R/doorframes.mp4"
python3 Tools/doorframe_review/motion.py "$R/detailBefore" "$R/detailAfter" "$R/motion.json"
```

The final two scripts require OpenCV; the comparison film also requires FFmpeg with libx264. The raw UE captures are ungraded 1280×720, with a fixed 30 Hz camera path and private test profiles. See `Docs/verification/doorframe-ownership/` for this run's results.
