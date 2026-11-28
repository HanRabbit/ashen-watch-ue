"""Import this rig and only its phase-matched clips. No maps or existing Hunter assets are edited."""

import unreal as u
import hashlib, json
from pathlib import Path

p = Path(u.Paths.project_dir()).resolve()
dest = "/Game/ThreePlayable/Characters/VeiledWarden"
e = u.EditorAssetLibrary
source = p / "Saved/WardenImport/AW_VeiledWarden.glb"
if e.does_directory_exist(dest) and e.list_assets(dest, recursive=True):
    # Never report success on a previous generation just because it has three animation clips.
    lock = json.loads((p / "SourceArt/characters/warden/umber-warden.json").read_text())
    assert (
        hashlib.sha256(source.read_bytes()).hexdigest() == lock["prepared_glb_sha256"]
    ), "Different prepared GLB: explicitly reimport/version the outfit first."
    for name, expected in lock["cooked_source_files"].items():
        uasset = p / "Content/ThreePlayable/Characters/VeiledWarden" / name
        assert hashlib.sha256(uasset.read_bytes()).hexdigest() == expected, (
            f"Unexpected existing outfit asset: {name}; verify before reimport."
        )
else:
    t = u.AssetImportTask()
    t.filename = str(source)
    t.destination_path = dest
    t.automated = True
    t.save = True
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    u.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
assets = {}
for path in e.list_assets(dest, recursive=True):
    a = u.load_asset(path)
    assets[path] = a.get_class().get_name()
    print("WARDEN_OBJECT", assets[path], path, flush=True)
(p / "Saved/WardenImport/assets.json").write_text(json.dumps(assets, indent=2))
assert (
    list(assets.values()).count("AnimSequence") == 3
    and list(assets.values()).count("SkeletalMesh") == 1
)
