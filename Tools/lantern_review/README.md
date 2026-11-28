# Lantern Grip Review

Narrow, real-input lantern fixture for the watchman's **actual right hand** and
the `WatchmanLantern` mesh. This is intentionally separate from the character
motion fixture and from the cinematic lighting review.

The test does not inject a pose, bone, Actor transform, light setting, or
animation after PIE starts. It seeds a temporary dusk checkpoint with
`HasLantern=true`, `LanternOn=true`, and `LanternOil=100`, then drives the normal
input path:

```text
on_idle -> F off -> F on -> RMB hold/raised -> W walk while raised
        -> RMB release/lowered -> F off_final
```

`RMB` is the real `EKeys::RightMouseButton` press/hold/release. `F` is the
normal lantern toggle binding. `W` is the normal movement binding. The test
reads back:

- the real `RightHand` wrist bone and `RightHandMiddle1` bone using exact
  normalized bone tokens (namespace and numeric export suffixes stripped, so
  `mixamorig_RightHand_035` matches but `RightHandIndex1_040` does not);
- the grip point as
  `Lerp(wristWorld, RightHandMiddle1World, 0.75) - FVector(0,0,1)` (1 cm down),
  not the wrist bone center;
- the top handle of the actual `WatchmanLantern` static mesh component, using
  the mesh local bounds `Max.Z` transformed by the component transform;
- the actual `HeldLantern` point light and the diagnostic
  `WatchmanLanternLight` component;
- `FDayState::LanternOn`, `LanternRaised`, `LanternOil`, actual light
  visibility/intensity, world grip height, grip gap, and the retained
  wrist-to-handle gap for old-project comparison;
- one viewport PNG per stage under `stills/`.

The `film/stages` or any other fixture is not used as a substitute for a live
sample. The stills are observation evidence only; they are not a performance
measurement.

## Run the baseline fixture

Build the editor/test module first. This tool does not build UE. From the
current tree, or from a fixed baseline clone after copying only
`Source/AshenWatchTests/Private/AshLanternGripTests.cpp` and
`Tools/lantern_review/` into it:

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
Tools/lantern_review/run_baseline_mac.sh
```

The script launches exactly one editor instance, creates a new
`Saved/LanternReview/lantern-XXXXXXXX` output directory, runs
`Ashen.Presentation.LanternGrip`, validates the Automation report, then runs
the offline analyzer. It does not run UBT and does not modify Content, maps,
Config, animation files, or the checkpoint outside that output directory.

If the baseline is expected to fail the grip/height checks while the correction
is being implemented, run the analyzer directly with `--report-only` after the
fixture has produced its CSV:

```bash
python3 Tools/lantern_review/analyze_lantern.py \
  --input Saved/LanternReview/lantern-XXXXXXXX \
  --output Saved/LanternReview/lantern-XXXXXXXX/lantern_analysis.json \
  --report-only
```

## Output

```text
$OUT/lantern_review.csv
$OUT/stills/01_on_idle.png
$OUT/stills/02_f_off.png
$OUT/stills/03_f_on.png
$OUT/stills/04_rmb_raised.png
$OUT/stills/05_walk_raised.png
$OUT/stills/06_rmb_release.png
$OUT/stills/07_f_off_final.png
$OUT/lantern_analysis.json
```

The CSV keeps the raw samples. The analyzer reports per-stage:

- `grip_gap_max_cm`, `grip_gap_median_cm`, and `grip_gap_p95_cm`;
- `wrist_to_handle_gap_max_cm`, `wrist_to_handle_gap_median_cm`, and
  `wrist_to_handle_gap_p95_cm` for legacy comparison. If an older project
  emits only `hand_*` columns, the analyzer falls back to those wrist/legacy
  coordinates and labels the report schema `legacy`;
- grip/top-handle heights and the raised-grip delta;
- actual `held_light_visible_fraction` and `lantern_mesh_visible_fraction`;
- oil start/end/delta and raised/oil burn windows;
- actual held-light intensity min/max/median and lit-only peak-to-peak flicker;
- `HeldLantern` versus `WatchmanLanternLight` visibility telemetry;
- GPU still comparisons (`mean_abs_luma` and a centered luma-difference ROI).

The narrow geometry checks use explicit conservative thresholds: raised
`grip_gap_max <= 12 cm`, raised `grip_gap_median <= 8 cm`, and raised grip
height at least `8 cm` above idle. These are review gates, not animation asset
changes. They intentionally expose the current handle-only raise behavior until
the active hand/mount correction is implemented.

## A/B contact sheet and JSON

`compare_fixtures.py` is the offline review wrapper:

```bash
before="$(cat /tmp/aw-grip-before)"
after="/path/to/latest/Saved/LanternReview/lantern-XXXXXXXX"
python3 Tools/lantern_review/compare_fixtures.py \
  --before "$before" --after "$after" \
  --out Saved/LanternReview/compare-aw-grip-final
```

It writes `aw-grip-before-after-contact.jpg`, seven per-stage `pairs/*.jpg`,
and `aw-grip-before-after.json`. The JSON records both input schemas, the
high-poly `SM_WatchLantern` reference, automation state/errors, actual log
markers, grip/shoulder/wrist metrics, and the stable active-action window.
The wrapper never converts a raw `walk_raised` release tail into a motion
claim: it checks `active_raised_samples`, `active_raised_flags_fraction`,
`active_raised_last_sample`, and `active_raised_travel_cm` separately from the
raw stage percentages. It also requires `gpu_stage_end_valid`: a `05_walk_raised`
still captured after W/RMB/raised has fallen back to zero is labelled invalid in
both JSON and the contact sheet.

The CSV/analyzer contract now carries actual shoulder, wrist, and
`RightForeArm` world coordinates in centimetres. When the forearm columns are
present, `wrist_bend` computes the right-wrist angle from
`RightForeArm -> RightHand(wrist) -> RightHandMiddle1`; the middle point is
recovered from the measured grip formula. Without those columns the analyzer
reports `unavailable` and does not fabricate an angle from a shoulder proxy.

`run_baseline_mac.sh` passes `-ForceRes -ResX=1280 -ResY=720` so the GPU
viewport cannot inherit a different desktop resolution. This tool itself does
not build or start the fixture when invoked for static checks.

## Baseline clone rule

Use the same `AshLanternGripTests.cpp` and `Tools/lantern_review/` in the fixed
baseline clone and in the latest tree. No other source, fixture, map, or
animation file is part of this test. The runner uses the fixed-step 30 Hz
capture mode and the temporary checkpoint described above.
