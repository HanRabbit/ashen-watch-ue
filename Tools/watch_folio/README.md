# 守夜值簿 · The Night Register

The title is set against the **live** courtyard, like the opening credits of a film. The title uses a light Song imprint; a single moving hairline indicates selection. The opposite side belongs to the church, not a badge or a caption. Pause reverses the composition so the playable character remains visible. There is no duplicate scene, exposure adjustment, or replacement camera.

The HUD uses feathered local shadows, not panels, to keep copy readable. Its resource display lists carried supplies only; the complete inventory (including zeroes), oil and repair costs are always available in the ledger. Introductory controls fade; full, remappable controls remain on pause. Disabled actions do not get pointer hit regions. The animated title mark is decoration and never moves the actual rows.

## Original artwork and display type

- `SourceArt/watch_folio/engraving.svg` contains the editable original lantern seal and six inventory cuts. The seal remains on the master, not as a UI badge. The cuts use distinct silhouettes at inventory size.
- `make_plates.py` assembles the cuts, a fixed Songti Light/Baskerville wordmark and a soft opacity field. Its offline master needs Pillow, NumPy, SciPy, librsvg and those macOS typefaces; no system fonts or SVG runtime are needed in the game.
- Live headings/menu labels use a separate runtime UFont backed by `WatchRegister`, a renamed subset of Noto Serif CJK SC Regular. `subset_display.py` records the pinned source revision and verifies the input digest; the checked-in OTF and uasset are already built. The SIL OFL and upstream copyright notice ship with the package. Small controls, warnings and readouts keep the original DroidSansFallback composite. The font regression checks the face resolved for the same Chinese codepoint in both roles.
- `import_plates.py` imports the two non-streaming UI textures and inline font into `/Game/ThreePlayable/UI`. Run via the full Unreal Editor with `-ExecutePythonScript`, not `-run=pythonscript`: on this engine the font factory uses initialized Slate even for automated imports. No gameplay meshes or world materials depend on these files.

## Check in game

Run `Tools/verify-playable-mac.sh package`, then `Tools/watch_folio/run_review.sh`. The second command starts the archived Development game twice with throwaway profiles. It checks the title hit-map against the actual menu indices, enters through controller key events, waits for screenshot completion, and checks the PNG dimensions. The 1280×720 fresh watch visits title, calibration, HUD, pause and tasks; the 960×540 replay resumes the existing dusk fixture (four title options, lit lamp) and skips calibration. The driver requires the existing isolated-profile gate and is excluded from shipping. An independent Metal PIE route (`Tools/verify-playable-mac.sh gpu`) exercises the raised lantern at night. These readbacks are UI witnesses, not performance samples.
