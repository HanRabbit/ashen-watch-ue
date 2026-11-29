"""UE editor commandlet: replace only SoundWaves; no map, visuals or gameplay assets are re-saved."""
import hashlib
import json
from pathlib import Path
import unreal as ue

here = Path(__file__).resolve().parent
src = here.parent / 'ash_atmosphere/generated/Audio'
bank = json.loads((here/'edits.json').read_text())['edits']
masters = json.loads((here/'masters.json').read_text())
assert bank.keys() == masters.keys() == {p.stem for p in src.glob('*.wav')}
for name, info in masters.items():
    wave = src / (name+'.wav')
    assert hashlib.sha256(wave.read_bytes()).hexdigest() == info['sha256'], name
    task = ue.AssetImportTask()
    task.filename = str(wave)
    task.destination_path = '/Game/ThreePlayable/Atmosphere/Audio'
    task.destination_name = name
    task.automated = task.replace_existing = True
    task.save = False
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    assert task.imported_object_paths, name
    sound = ue.load_asset(task.imported_object_paths[0]); assert isinstance(sound, ue.SoundWave), name
    sound.set_editor_property('looping', name.startswith('AMB_'))
    sound.set_editor_property('compression_quality', 90)
    # Keep the first audio chunk of each short, interactive take resident (not the long room beds).
    if not name.startswith('AMB_'):
        sound.set_editor_property('loading_behavior', ue.SoundWaveLoadingBehavior.RETAIN_ON_LOAD)
    assert abs(sound.get_editor_property('duration') - info['frames']/48000.) < .024, name
    assert sound.get_editor_property('num_channels') == info['channels'], name
    assert ue.EditorAssetLibrary.save_loaded_asset(sound, False), name
ue.log(f'ASH_FIELD_AUDIO_IMPORT_OK waves={len(masters)}')
