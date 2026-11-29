# Ashen Watch · field recordings

All game audio in ThreePlayable uses licensed recordings or performed Foley. No oscillator, noise generator, AI voice, procedural source, or network call is used to play or rebuild the bank. The historical `ash_atmosphere/generated/Audio` path now holds mastered **recordings** for compatibility with the existing SoundWave import paths. The old synth was removed; the atmosphere generator and importer now only build visual assets.

* `edits.json`: original work, performer/recordist, license, evidence, exact downloaded rendition and its SHA-256, and the source edit decision for every take. The source is the site's public HQ MP3 rendition; do not bill these as the uncompressed field masters. The renderer does not need the downloads.
* `masters.json`: hashes and PCM shape of the edited 48 kHz, 16-bit WAVs. `Content/ThirdPartyNotices/Field-Recordings.txt` ships in the Mac bundle.
* Walking and running each have three separate recorded contacts on wood, stone and mud. Contact events select a nonrepeating take per gait/surface; fabric plays softly every other step. Raising and lowering the lantern play a real suspension chain, not the wind-chain puzzle cue.
* The wind, chapel and cellar have different room perspectives. Gatehouse fire has a position; mono breathing and chain-drag follow the shades on their own floor. The mix makes room for the existing threat signals without awarding additional strikes, noise investigations or damage.
* Loops use tail/head overlap edits rather than audible fades to black. One-shots have short edge fades and retain the first compressed chunk; beds stream normally. Only audible beds occupy active voices.

## Rebuild / verify

From the UE root (`ENGINE` is the Engine directory):

```sh
# An exact-hash check protects against a changed source rendition. ffmpeg, numpy and curl are needed only to remaster.
python3 Tools/field_audio/master.py "$HOME/Library/Caches/ash-field-recordings" --fetch
"$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$PWD/AshenWatch.uproject" -run=pythonscript \
  "-script=$PWD/Tools/field_audio/import_bank.py" -unattended -NullRHI
python3 Tools/field_audio/check.py
Tools/verify-playable-mac.sh test
Tools/verify-playable-mac.sh package
```

To check actual sound, use three *fresh* packaged route directories (not the silent automation tests). The Development-only `-AshReviewSound` records the game's main stereo submix, not a microphone, and keeps the wave beside the route result. The cellar and courtyard shade checkpoints only choose initial conditions: normal AI selects the attack, hits or recoils; the player raises the actual lantern in the grey run. The live review skips the wait for nightfall. The shade driver uses a fixed simulation step: these are mix checks, not wall-clock latency benchmarks.

```sh
route=Tools/cinematic_review/run_route.sh
# game: immutable Play-ThreePlayable.command; proof: absolute, fresh parent directory.
mkdir -p "$proof"
ASH_ROUTE_SHOTS=0 "$route" "$game" "$proof/walk" -AshReviewSound
ASH_ROUTE_CHECKPOINT="$PWD/Tools/two_shades/live-checkpoint.json" "$route" "$game" "$proof/grey" -AshReviewLiveShades -AshReviewSound
ASH_ROUTE_CHECKPOINT="$PWD/Tools/field_audio/cellar-dusk.json" "$route" "$game" "$proof/wraith" -AshReviewLiveShades -AshReviewCellarStrike -AshReviewSound
python3 Tools/field_audio/check.py "$proof"
```
