# Motion Review

Real-input PIE replay for the watchman presentation. This directory and the
new `AshMotionReplayTests.cpp` are test-side only; character runtime code is not
changed.

## Why a separate replay

`Tools/verify-presentation-mac.sh` and
`Source/AshenWatchTests/Private/AshPresentationPIETests.cpp` remain the old
baseline. Its `Ashen.Presentation.MotionAndCourt` run uses the stage prefix:

```text
idle -> walk -> sprint -> stop -> strafe -> back -> settle
```

It has no 180-degree turn and no diagonal movement. The new replay keeps that
prefix exactly so the old `motion.csv` remains comparable, then appends:

```text
turn180 -> walk_after_turn -> diag_forward_right -> diag_stop
```

## Replay contract

- W/A/S/D and LeftShift are delivered through
  `APlayerController::InputKey`, not by editing `FWalker`.
- The 180-degree phase scripts the controller's aim yaw. No Actor location,
  Walker, rotation component, pose or bone is directly injected. Actor facing
  is read back from the Pawn after the controller yaw changes.
- Sampling uses world time, not a frame counter. Every stage ends by elapsed
  PIE time.
- The runner uses `-UseFixedTimeStep -FPS=30` for repeatable capture.
- The analyzer never assumes a row count: it uses stage time windows and
  duration-normalized travel. A different capture rate can be analyzed, though
  the runner's fixed-step 30 Hz is the intended evidence mode.
- `MOTION_CAPTURE=1` saves one witness-camera PNG at each stage entry. Without
  it, only CSV telemetry is written, so the test is not a screenshot benchmark.

## Stage table

| Stage | Command | Duration |
|---|---|---:|
| `idle` | none | 0.65 s |
| `walk` | W | 1.85 s |
| `sprint` | W + Shift | 1.55 s |
| `stop` | release | 0.65 s |
| `strafe` | D | 1.00 s |
| `back` | S | 0.90 s |
| `settle` | none | 0.55 s |
| `turn180` | scripted +180° control yaw, no movement | 0.90 s |
| `walk_after_turn` | W on the new facing | 1.20 s |
| `diag_forward_right` | W + D | 1.20 s |
| `diag_stop` | release | 0.65 s |

## CSV: `motion_review.csv`

The important columns are:

- `sim_x_m/sim_y_m/sim_z_m`: the Pawn's actual simulation pose in metres.
- `world_x_cm/world_y_cm/world_z_cm`: the displayed Actor world location.
- `actor_yaw_deg`, `actor_forward_x/actor_forward_y`, `actor_right_x/actor_right_y`: actual Actor
  facing and its world-space horizontal axes.
- `mesh_world_yaw_deg`: actual `USkeletalMeshComponent` world yaw before the Hunter
  visual correction.
- `mesh_axis_yaw_deg`: `mesh_world_yaw_deg - HunterVisualYawOffsetDegrees`, explicitly
  corrected for the Hunter `-90°` mesh convention. Compare this by delta, not as an
  asset-authored absolute orientation.
- `mesh_axis_yaw_stage_delta_deg` and `mesh_axis_to_actor_deg`: corrected mesh-axis change
  and residual against the Pawn facing.
- `control_yaw_deg`: the scripted/real controller aim yaw.
- `delta_x_cm/delta_y_cm/delta_cm`: measured displayed displacement.
- `path_speed_mps`, `forward_speed_mps`, `right_speed_mps`, `forward_dot`:
  displacement projected onto the actual Actor axes.
- `gait`, `gait_phase`, `cadence_hz`, `stride_m`, `measured_speed_mps`: the
  presentation component's actual state.
- `left_planted/right_planted`, plant counts and foot world coordinates: foot
  contact evidence, not just a static solver output.

## Run

Build the editor/test module first; this repository task did not run UBT or UE.

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
Tools/motion_review/run_mac.sh
```

With stable stage keyframes:

```bash
MOTION_CAPTURE=1 Tools/motion_review/run_mac.sh
```

With continuous action film (after camera setup, one global warmup of at most
three frames, then every CSV sample including turn/stop transitions) plus one
first-frame keyframe per stage:

```bash
MOTION_FILM=1 Tools/motion_review/run_mac.sh
```

The film output is:

```text
film/frames/%04d.png       # every frame after the one global warmup
film/stages/%02d_<stage>.png
film/index.csv             # map film frame -> CSV frame/time/stage
```

`MOTION_CAPTURE=1` is the only stable-pose still path. It must not be used for
video continuity; `MOTION_FILM=1` deliberately does not filter actions.

Compare against a same-schema baseline replay:

```bash
MOTION_FILM=1 Tools/motion_review/run_mac.sh \
  /path/to/baseline/Saved/MotionReview/replay-XXXXXXXX
```

Or run the analyzer directly:

```bash
python3 Tools/motion_review/analyze_motion.py \
  --after /path/to/latest/Saved/MotionReview/replay-XXXXXXXX \
  --before-replay /path/to/baseline/Saved/MotionReview/replay-XXXXXXXX
```

For the fixed baseline clone, put the same test-side files in that clone and
run the identical command there first. The test file and `Tools/motion_review`
depend only on existing public test/runtime APIs; they do not change character
runtime code. Then pass the baseline output directory to the latest tree run:

```bash
# in the fixed baseline clone, after copying/checking out the two test-side files
MOTION_FILM=1 Tools/motion_review/run_mac.sh

# in the latest tree, pass that baseline output directory
MOTION_FILM=1 Tools/motion_review/run_mac.sh /path/to/baseline/Saved/MotionReview/replay-XXXXXXXX
```

The runner launches one editor instance, waits for the Automation report, then
runs `analyze_motion.py`. It does not launch a second UE process and is not a
GPU/frame-time benchmark.

## Offline A/B film (existing PNGs only)

`make_ab_film.py` turns two already-captured replay directories into one
continuous side-by-side review. It never starts UE, never runs a build, and
never writes into either replay directory. The edit is aligned by
`(stage, csv_frame)`, so it works even when the two sides have different film
index lengths.

```bash
p="$(cat /tmp/awfilm-before)"
python3 Tools/motion_review/make_ab_film.py \
  --before "$p" \
  --after /path/to/latest/Saved/MotionReview/replay-XXXXXXXX \
  --out /tmp/aw-motion-ab \
  --hud all
```

This produces:

```text
/tmp/aw-motion-ab/ab_motion.mp4
/tmp/aw-motion-ab/ab_timeline.csv
/tmp/aw-motion-ab/ab_motion_manifest.json
```

Use `--plan-only` to write the CSV and manifest without invoking ffmpeg. For a
short diagnostic window, use `--start-master-frame N --max-master-frames N`;
that is a smoke/testing option, not an acceptance edit.

The timeline is the union of both CSV sample timelines, ordered by the eleven
stage names and then `csv_frame`. Each master sample emits one video frame. If a
side has no PNG for that sample, the last actual PNG is held and the picture is
labelled `HOLD`, `MISSING_PNG`, or `PRE_ROLL` with its count. A missing frame is
never removed from the timeline and `film/stages` is never substituted for a
continuous frame. This is intentional: the old baseline's `turn180` has no
film frames, so that segment remains visible as a clearly labelled hold rather
than disappearing from the edit.

The first CSV samples before the first `film/index.csv` entry are marked
`PRE-ROLL`; the top banner also states the global camera warmup contract
(default `--warmup-frames 3`). The replay's `film/stages` stills are only stage
keys, not continuous evidence, and are not used as fallback images.

HUD options:

| Option | Instrumentation |
|---|---|
| `--hud input` | Real W/S/A/D/Shift command, stage action and `PlayerController::InputKey` provenance |
| `--hud speed` | Path, forward, right and measured speed plus gait state |
| `--hud yaw` | Actor yaw, mesh world yaw (`MW`), Hunter-corrected mesh axis (`MA`), aim yaw, residual and stage-relative turn delta |
| `--hud feet` | Left/right planted flags, plant counts and actual foot world coordinates |
| `--hud all` | All four families, default |
| `--hud none` | Stage/contract banner only |

`ab_timeline.csv` records each side's exact/held/pre-roll status, mapped film
frame, CSV frame, yaw and foot telemetry. It keeps both `mesh_world_yaw_deg`
(the asset mesh rotation) and `mesh_axis_yaw_deg` (after the Hunter `-90°`
correction); compare the mesh-axis by delta, not as an authored absolute
direction. `ab_motion_manifest.json` records the
union alignment, all missing/held counts, input paths, exact ffmpeg command and
ffprobe evidence. The script requires only Python's standard library and
ffmpeg; this machine's ffmpeg has no drawtext/subtitles, so the HUD is rendered
as a deterministic RGBA PNG sequence with an embedded bitmap font.

The frozen old fixture is a useful offline smoke because its continuous film is
incomplete: the same-side smoke run (`--before "$p" --after "$p"`) produced
336 output frames at 30 Hz from 336 CSV samples, with 5 `PRE_ROLL`, 230
`EXACT`, and 101 `HOLD` selections per side. All 27 `turn180` rows remained in
the edit as labelled holds. That run is plumbing evidence only; a real A/B
review still needs both the old and new replay directories.

## Analysis

`analyze_motion.py` writes `motion_analysis.json` and checks:

- stage presence, monotonic time, repeated samples;
- idle and release speed decay;
- walk/run speed and forward-axis alignment;
- strafe lateral displacement and near-zero forward component;
- backward displacement opposite Actor forward;
- 180-degree Actor/controller/mesh-axis yaw change and no stationary translation;
- turn metrics with the last `0.30 s` as the steady tail: `settled_time_2deg_s`,
  `settled_time_0_5deg_s`, `steady_max_abs_error_deg`, raw peak angular speed,
  peak per-sample mesh step and overshoot; final facing/error is checked separately;
- corrected mesh-axis tracking of Actor facing outside turn transitions, with the
  Hunter offset removed; raw turn-frame mesh lag remains in CSV and is not erased;
- post-turn forward movement on the new Actor axis;
- diagonal forward+right components;
- orthonormal Actor forward/right axes;
- Actor/controller facing agreement outside the intentional turn transient;
- optional old-baseline common-stage speed/duration comparison;
- film index/PNG continuity and all 11 stage keyframes, when `MOTION_FILM=1`.

The runner passes the optional directory to `--before-replay`. If that path is
the same-schema 11-stage replay, comparison uses all eleven stages
(`all_11`), including mesh-axis turn deltas and diagonal direction telemetry. If
it is a legacy `MotionAndCourt` directory, comparison falls back to the seven
common stages (`legacy_prefix`).

## Evidence boundary

This test proves that real PIE input produces the expected displayed Actor
trajectory, facing and presentation telemetry. It does not prove visual quality,
animation aesthetics, GPU frame time, or a packaged-build performance target.
Those remain separate acceptance checks.
