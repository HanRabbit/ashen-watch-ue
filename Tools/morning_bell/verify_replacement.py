#!/usr/bin/env python3
"""Read-only replacement audit for the standalone courtyard morning bell.

This loads /Game/Maps/ThreePlayable only to inspect actor tags and transforms.
It never saves the level and never edits any actor.

Run:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/morning_bell/verify_replacement.py -unattended -NullRHI

Set AW_MORNING_BELL_REQUIRE_ACTOR=1 to fail while the new actor has not yet
been placed in the map.
"""
from __future__ import annotations

import json
import os

import unreal as ue

MAP = '/Game/Maps/ThreePlayable'
LEGACY_TAGS = ('AW_Prop_morningBell', 'AW_Prop_bellClapper', 'AW_Prop_bellMount')
NEW_TAG = 'AW_MorningBell'
REQUIRE_ACTOR = os.environ.get('AW_MORNING_BELL_REQUIRE_ACTOR') == '1'
AUTHORED_PIVOT = ue.Vector(136.0, -104.0, 300.0)


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def tags_of(actor):
    return {str(tag) for tag in actor.tags}


def actor_class_name(actor):
    return actor.get_class().get_name()


def main():
    require(ue.EditorAssetLibrary.does_asset_exist(MAP), 'Missing map ' + MAP)
    level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    require(level.load_level(MAP), 'Cannot load ' + MAP)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem).get_all_level_actors()

    new_actors = [
        actor for actor in actors
        if actor_class_name(actor) == 'AshMorningBell' or NEW_TAG in tags_of(actor)
    ]
    legacy = {tag: [] for tag in LEGACY_TAGS}
    for actor in actors:
        tags = tags_of(actor)
        for tag in LEGACY_TAGS:
            if tag in tags:
                legacy[tag].append(actor)

    report = {
        'map': MAP,
        'newActorTag': NEW_TAG,
        'newActors': [],
        'legacyTagCounts': {tag: len(items) for tag, items in legacy.items()},
        'verdict': '',
    }
    for actor in new_actors:
        loc = actor.get_actor_location()
        rot = actor.get_actor_rotation()
        try:
            suppress = bool(actor.get_editor_property('bSuppressLegacyActorsOnBeginPlay'))
        except Exception:
            suppress = None
        report['newActors'].append({
            'label': actor.get_actor_label(),
            'class': actor.get_class().get_path_name(),
            'location': [loc.x, loc.y, loc.z],
            'rotation': [rot.roll, rot.pitch, rot.yaw],
            'suppressesLegacy': suppress,
        })

    require(len(new_actors) <= 1, f'Expected at most one {NEW_TAG}; found {len(new_actors)}')
    for actor in new_actors:
        loc = actor.get_actor_location()
        drift = (loc - AUTHORED_PIVOT).length()
        require(drift <= 8.0, f'{actor.get_actor_label()} is {drift:.1f} cm from authored hinge pivot (max 8 cm)')
        rot = actor.get_actor_rotation()
        require(abs(rot.roll) < 0.1 and abs(rot.pitch) < 0.1 and abs(rot.yaw) < 0.1,
                f'{actor.get_actor_label()} must stay at identity rotation; found {rot}')

    legacy_total = sum(len(items) for items in legacy.values())
    if not new_actors:
        report['verdict'] = 'not-wired-yet'
        if REQUIRE_ACTOR:
            raise RuntimeError('No AshMorningBell actor is placed in ' + MAP)
    elif legacy_total == 0:
        report['verdict'] = 'clean-replacement'
    else:
        for actor in new_actors:
            suppress = actor.get_editor_property('bSuppressLegacyActorsOnBeginPlay')
            require(bool(suppress),
                    'Legacy bell actors remain in the map; enable bSuppressLegacyActorsOnBeginPlay or remove them')
        report['verdict'] = 'runtime-suppression'

    ue.log('ASH_MORNING_BELL_REPLACEMENT ' + json.dumps(report, ensure_ascii=False, sort_keys=True))
    ue.log('ASH_MORNING_BELL_REPLACEMENT_OK ' + report['verdict'] + ' (level not saved)')


if __name__ == '__main__':
    main()
