# Vale and window light

`AshWeatherPassage` projects the dome's low-frequency moving cloud field onto the directional key, places three native local fog volumes **beyond** the accessible court, and evaluates exposure at the active view in a feathered gatehouse, nave or underground bay. The cloud function and local media switch off on the low budget. The cloud term fades before night; hand-held and wall lights do not inherit the cloud function. `AshGatehouseDaylight` handles a diffuse-only first-return approximation at the intersection of the west window's ray and the nave's side wall. No new room-filling point light or second GI bounce. The glass graph adds local transmission thickness against the original quarried panes, not a refraction-screen warp.

The actual cooked materials are included. If rebuilding them, run `Tools/ash_atmosphere/import_weather_sky.py`, `Tools/immersion_review/import_weather.py`, and `Tools/cinematic_glass/build_glass.py` with UnrealEditor's PythonScript commandlet; `ground_cover.hlsl` takes its DeckNoise helpers from the sky source. Package with `Tools/verify-playable-mac.sh package`, then check the complete cook for shader fallbacks even if UAT succeeds.

Capture an immutable old package and the candidate with the same fresh profile/quality/viewport. `run_route.sh` copies game captures out of the app sandbox and never uses the player's save:

```sh
ASH_REVIEW_QUALITY=2 ASH_VIEWS="$PWD/Tools/immersion_review/views.csv" bash Tools/cinematic_review/run_route.sh "$OLD_LAUNCHER" "$OUT/before" -AshReviewGallery
ASH_REVIEW_QUALITY=2 ASH_VIEWS="$PWD/Tools/immersion_review/views.csv" bash Tools/cinematic_review/run_route.sh "$NEW_LAUNCHER" "$OUT/after" -AshReviewGallery
python3 Tools/immersion_review/contact_sheet.py "$OUT/before" "$OUT/after" "$OUT/report"
```

Review the originals as well as the image pair: detail should remain legible on the sunlit rock and the nearer treeline. Keep the source/window brightest in the gatehouse and the stone return on the *receiver*, not across the nave. Report render-time percentiles from **separate real-input runs** with `ASH_ROUTE_SHOTS=0`, not from fixed-camera QA or the fixed-step ghost film. Tests: `AshenWatch.Atmosphere.ShelteredEye`, `Ashen.Art.TripoShadePerformance` and the full gameplay suite.
