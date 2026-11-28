# Clerestory / 高窗

The gallery is a packaged Metal capture, not an editor preview. Run the same seven-camera route in two immutable builds (fresh directories/isolated profiles):

```sh
bash Tools/clerestory_review/capture.sh "$launcher" "$out/morning" morning
bash Tools/clerestory_review/capture.sh "$launcher" "$out/midday" midday
bash Tools/vesper_review/review.sh "$launcher" "$out/night" night
uv run --with pillow python Tools/clerestory_review/compare.py "$old/morning" "$out/morning" "$report/morning" nave west-window votive court fir-rampart ridge-walk home
```

- Morning is a regular new game. Midday sets **only the atmosphere director** to `Day,180 s`; the utility requires engine acknowledgement from the single live instance. It does not represent advancing the player's watch by 180 s. Night comes from an isolated dusk checkpoint; wait for the simulation to enter night naturally.
- The metric is encoded Rec.601 luma on the original PNG, not lux. Fixed rectangles sample the stair in shadow, the morning-lit paving, and the upright face of the column which receives the steeper midday light. Sky, flame and exposure settle in real time; these aren't pixel-locked scenes. Labels and downsampling are the only changes to the JPGs.
- The ridge finish uses the original imported albedo, normal and roughness textures. Rebuild its master and the two instances using the editor PythonScript commandlet on `build_ridge_finish.py`. Rebuild the west glass via `Tools/cinematic_glass/build_glass.py`, and the daylight sky via `Tools/ash_atmosphere/import_weather_sky.py`. The two ground-level banks at the east arcade and north arch reuse a non-emissive volume graph; build the new graph with `build_groundair.py`. The banks are hidden on low quality and fade out before night. No map save is needed.
