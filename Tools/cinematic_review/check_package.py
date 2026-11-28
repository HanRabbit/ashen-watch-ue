#!/usr/bin/env python3
"""Reject missing cooked assets *and* silent visual fallback in the real ThreePlayable launcher."""
import argparse
import re
from pathlib import Path

MOUNTS = {
    'distant forest': 'runtime overrides applied to 43 components; 24 branch-cluster tree sectors (3200 trees)',
    'mature tree replacement without double-drawing': 'ASH_STORM_FIR_MOUNTED mature_instances=398 total_forest=3200',
    'original material bindings': 'replaced 34 on 7 component(s); missing=0',
    'spawn floor on visible renderer': 'ASH_GATE_FLAGS_BOUND renderer=SM_AW_Scene_Architecture_OpaqueNanite',
    'split scene renderers': 'section split 4 source component(s) into 4 opaque Nanite + 3 nonopaque renderer(s)',
    'ridge keep + footing': 'keep cut atomic replacement=success (3 source component(s)); RidgeKeep=attached; foundation=attached; RidgeCrag=attached',
    'Greywacke skyline': 'ASH_HORIZON_CREST_MOUNTED', 'rock foundation V2': 'V2 crag instances=7',
    'embroidered church hanging': 'ASH_CHOIR_BANNER_MOUNTED lod0=164998',
    'approved original hood (retired double face excluded)': 'ASH_CINEMATIC_HOOD status=fallback reason=retired_face_shell_using_original_outfit',
    'cloth shading only on the two fabric slots': 'ASH_WATCHMAN_WOOL_BOUND slots=2',
    'held lantern': 'ASH_HELD_LANTERN_MOUNTED triangles=179998 wick_cards=2',
    'right hand carry chain': 'wrist=mixamorig_RightHand_035 palm=mixamorig_RightHandMiddle1_044',
    'choir wall candles': 'ASH_CHOIR_VOTIVE_MOUNTED tris=155000 wicks=3',
    'authored glass': 'ASH_QUARRY_GLASS_BOUND', 'perforated lead mask': 'ASH_QUARRY_CAMES_BOUND',
    'frosted chimney profile':'ASH_CHIMNEY_GLASS_PROFILE held=1 wall=1', 'interior stone':'ASH_SHELTERED_STONE active_slots=2',
    'banked coals':'ASH_FUEL_BED mounted=1', 'local masonry history':'ASH_INTERIOR_HISTORY masonry_decals=4',
    'fixed-step furniture collision': 'ASH_COURT_DRESSING_OK props=2 bench=1 lectern=1 collision=step_input_box_set',
    'well': 'ASH_CINEMATIC_HERO_WELL_MOUNTED', 'stone relief': 'ASH_CHAPEL_RELIEF_MOUNTED',
    'workbench': 'ASH_COURT_DRESSING_MOUNT bench', 'choir lectern': 'ASH_COURT_DRESSING_MOUNT lectern',
}
# Cooked default-material fallback is generally just a Warning; a clean process exit is insufficient.
FALLBACK = re.compile(r'Fatal error:|Please fix material usage flag|Failed to compile Material|Default Material will be used in game|missing (?:the )?(?:bUsedWithNanite|usage flag)|(?:Failed to find object|SkipPackage|Couldn.t find file for package).*?(?:/Game/ThreePlayable/|/Engine/EngineFonts)', re.I)
VSM = re.compile(r'\[VSM\].*(?:queue overflow|队列溢出)', re.I)

def inspect_log(text, *, assets=True, require_warden=False):
    for marker in ("Game class is 'AshPlayMode'", 'Bringing World /Game/Maps/ThreePlayable', 'Game engine shut down'):
        if marker not in text: raise ValueError('incomplete packaged run: '+marker)
    bad = [line for line in text.splitlines() if FALLBACK.search(line)]
    if bad: raise ValueError('material/asset failure:\n'+'\n'.join(bad[:10]))
    if assets:
        mounts=MOUNTS.copy()
        if require_warden or 'ASH_WARDEN_MOUNTED' in text:
            del mounts['approved original hood (retired double face excluded)'],mounts['cloth shading only on the two fabric slots']
            mounts.update({'new skinned watchman':'ASH_WARDEN_MOUNTED skin=AW_VeiledWarden joints=52','right hand carry chain':'wrist=RightHand palm=RightHandMiddle1','soft sources':'ASH_SOFT_PRACTICALS lantern=15.0/19.0 hearth=37.0/43.0'})
            if require_warden: mounts['umber cloth on live mesh']='ASH_WARDEN_SURFACE M_UmberWatchcloth'
            if 'ASH_CINEMATIC_HOOD status=' in text: raise ValueError('legacy outfit attempted on the new body')
        if 'ASH_ARCHITECTURE_RELIEF ' in text:
            relief = re.search(r'ASH_ARCHITECTURE_RELIEF render_lod0=(\d+) visual_collision=0 original_mesh=architecture macro_bounce=1', text)
            if not relief or int(relief[1]) <= 159703:
                raise ValueError('relief: missing detailed visible mesh, original movement surface or separate bounce geometry')
        absent = [key for key, marker in mounts.items() if marker not in text]
        if absent: raise ValueError('missing runtime mounts: '+', '.join(absent))
    return {'vsm_queue_warnings':sum(bool(VSM.search(line)) for line in text.splitlines()), 'full_mounts_checked':assets}

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__);parser.add_argument('log',type=Path);args=parser.parse_args()
    print('Packaged scene:', inspect_log(args.log.read_text(errors='replace'),require_warden=True))
