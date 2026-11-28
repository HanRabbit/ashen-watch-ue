# Cinematic Hero Motion Review — final14

Status: **validated with residual — ready for mainline visual acceptance**

- Final replay: `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/MotionReview/replay-UfUljylN`
- Frozen baseline: `/private/tmp/aw-cinema-baseline.Ohp09nd7/Saved/MotionReview/replay-YxVVYjH0`
- Automation: `Success`; `45` checks, `0` failed; `336` data rows; `333` film frames; `11` stage keys.
- Sprint average: `3.100 m/s`.
- A/B video: `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-ab.mp4` (`1920×540`, `11.2s`, `336` frames).
- Full timeline, aligned by `(stage, csv_frame)`, no action filtering. Baseline holds are labeled (`101`); after holds `0`.

## Quantified contact comparison

| stage | old quiet proxy cm | new quiet proxy cm | assessment |
|---|---:|---:|---|
| walk | 0.0818 | 0.0174 | strong improvement |
| diag_forward_right | 0.0571 | 0.0227 | improvement |
| sprint | 0.2507 | 0.0499 | quieter-foot improvement; residual left-side median |
| walk_after_turn | 0.4436 | 0.0174 | improvement |
| strafe | 0.0744 | 0.0733 | comparable |
| back | 0.0358 | 0.0375 | comparable |

Walk planted medians: left `0.3376 → 0.0175 cm/frame`; right `0.6594 → 0.2810 cm/frame`. This is the primary regression fix.

Sprint quieter-foot proxy `0.2507 → 0.0499`; sprint left-side median is `0.7245 cm/frame` versus old `0.2507`. Treat sprint as a visual-review residual, not a universal per-foot win.

## Stop / diagonal settle

- Stop final: both planted=`True`, speed `0.000 m/s`, raw evaluated-bone foot separation `28.33 cm`; quiet dual-airborne frames `0`.
- Diagonal stop final: both planted=`True`, speed `0.000 m/s`, raw evaluated-bone foot separation `24.51 cm`; quiet dual-airborne frames `0`.
- These are evaluated-bone distances, not the earlier visual scissor proxy; use the MP4 and JPEGs for final visual acceptance.

## Artifacts

- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-ab.mp4`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-ab-manifest.json`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-ab-timeline.csv`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-walk-planted.jpg`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-stop-closed.jpg`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-diag-stop-closed.jpg`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14.csv`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-analysis.json`
- `/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-compare.txt`

## Change scope

Only presentation foot planning in `Source/AshenWatch/Private/AshCharactersGait.cpp` was changed for this pass: steady straight walk uses the legacy contact-window phase/launch decision; stop, side, reverse, diagonal and turn transitions retain the new recovery/live-steer path. Lantern wrist IK, simulation, camera, and test sources were not changed in this pass.
