#!/usr/bin/env python3
"""Sample the ThreePlayable leaf sweeps against source triangles in UE centimetres.

Requires NumPy and the offline ThresholdCraft and AshMechanisms exports under Saved.
Checks crossings of noncoplanar surfaces. The deployed map and Nanite LODs are
outside this source-space check.
"""
from functools import lru_cache
import json
import math
from pathlib import Path
import re
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'SourceArt/three'
PRIVATE = ROOT / 'Source/AshenWatch/Private'
sys.path.insert(0, str(ROOT / 'Tools/cinematic_chapel_daylight'))
from inspect_chapel_windows import accessor, read_glb

EDGES = ((0, 1), (1, 2), (2, 0))
REGIONS = {
    'gatehouse': ((-246, -305, -2), (235, 207, 380)),
    'chapel': ((930, -1890, 39), (1580, -1450, 420)),
}


@lru_cache(None)
def meshes(path):
    doc, binary = read_glb(path)
    result = {}
    for node in doc['nodes']:
        if 'mesh' not in node:
            continue
        assert not set(node) & {'matrix', 'translation', 'rotation', 'scale', 'children'}, node
        parts = []
        for primitive in doc['meshes'][node['mesh']]['primitives']:
            assert primitive.get('mode', 4) == 4
            positions = accessor(doc, binary, primitive['attributes']['POSITION'])[:, [0, 2, 1]]
            indices = (accessor(doc, binary, primitive['indices']) if 'indices' in primitive
                       else np.arange(len(positions)))
            parts.append(positions[indices.reshape(-1, 3)].astype(float) * 100)
        result[node['name']] = np.concatenate(parts)
    return result


def nearby(triangles, lo, hi):
    return ((triangles.max(axis=1) >= lo) & (triangles.min(axis=1) <= hi)).all(axis=1)


def transform(triangles, pivot, yaw, scale=(1, 1, 1)):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return (triangles * scale) @ np.array(((c, s, 0), (-s, c, 0), (0, 0, 1))) + pivot


def segment_hits(start, end, triangles):
    direction = end - start
    a, b = triangles[..., 1, :] - triangles[..., 0, :], triangles[..., 2, :] - triangles[..., 0, :]
    cross = np.cross(direction, b)
    det = np.sum(a * cross, axis=-1)
    valid = abs(det) > 1e-9
    inv = np.divide(1., det, out=np.zeros_like(det), where=valid)
    origin = start - triangles[..., 0, :]
    u = np.sum(origin * cross, axis=-1) * inv
    cross = np.cross(origin, a)
    v = np.sum(direction * cross, axis=-1) * inv
    depth = np.sum(b * cross, axis=-1) * inv
    return valid & (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (depth >= -1e-6) & (depth <= 1 + 1e-6)


class Surface:
    def __init__(self, triangles):
        self.triangles = triangles
        self.lo, self.hi = triangles.min(axis=1), triangles.max(axis=1)

    def crosses(self, moving):
        lo, hi = moving.min(axis=1), moving.max(axis=1)
        near = np.flatnonzero(((self.lo <= hi.max(axis=0)) & (self.hi >= lo.min(axis=0))).all(axis=1))
        i, j = np.nonzero((lo[:, 0, None] <= self.hi[near, 0]) & (hi[:, 0, None] >= self.lo[near, 0]))
        j = near[j]
        overlap = ((lo[i, 1:] <= self.hi[j, 1:]) & (hi[i, 1:] >= self.lo[j, 1:])).all(axis=1)
        a, b = moving[i[overlap]], self.triangles[j[overlap]]
        return any(segment_hits(a[:, x], a[:, y], b).any() or segment_hits(b[:, x], b[:, y], a).any()
                   for x, y in EDGES)


def scene(region, include_legacy_keeper=False):
    lo, hi = REGIONS[region]
    parts = []
    for layer in ('architecture', 'landmarks', 'floors', 'furniture', 'day-props/DayProps'):
        for name, triangles in meshes(SOURCE / f'{layer}.glb').items():
            if include_legacy_keeper or name != 'SM_AW_Prop_gatehouseKeeper':
                parts.append(triangles[nearby(triangles, lo, hi)])
    return np.concatenate(parts)


def craft(name):
    name = 'SM_AW_Craft_' + name
    return meshes(ROOT / f'Saved/ThresholdCraft/{name}.glb')[name]


def vector(values):
    return np.array([float(value) for value in values.split(',')])


def native_fit():
    code = (PRIVATE / 'AshThresholdCraft.cpp').read_text()
    header = (PRIVATE / 'AshThresholdCraft.h').read_text()
    gate = re.search(r'GatehouseHinge\(([^)]+)\)', header)
    fits = {}
    for id_, symbol in (('gatehouse', 'Gatehouse'), ('chapelFrontL', 'ChapelL'), ('chapelFrontR', 'ChapelR')):
        definition = re.search(rf'\b{symbol}Fit\{{\{{([^}}]+)\}},\s*([^,]+),\s*TEXT\("AW_OpenYaw=([^"]+)"\),'
                               r'\s*(?:AshThreshold::GatehouseHinge|\{([^}]+)\}),\s*\{([^}]+)\},'
                               r'\s*TEXT\("AW_OpenYaw=([^"]+)"\)\};', code)
        assert definition, f'Could not read the native fit for {id_}'
        authored, closed, old_swing, pivot, scale, swing = definition.groups()
        fits[id_] = (vector(authored), float(closed), float(old_swing),
                     vector(pivot or gate.group(1)), vector(scale), float(swing))
    arris = re.search(r'ChapelArrisOrigin\(([^)]+)\)', code)
    return fits, vector(arris.group(1))


def latch():
    code = (PRIVATE / 'AshMechanismGateLatch.cpp').read_text()
    parts = meshes(ROOT / 'Saved/MechanismExport/AshMechanisms.glb')

    def part(name):
        return parts['SM_AW_Mechanism_' + name]

    def relative(name):
        return vector(re.search(rf'{name}->SetRelativeLocation\(FVector\(([^)]+)\)\)', code).group(1).replace('f', ''))

    keeper = part('GatehouseBoltKeeper') + vector(re.search(r'Keeper->SetWorldLocationAndRotation\(FVector\(([^)]+)\)', code).group(1))
    bracket = part('GatehouseBoltBracket')
    repair_pos = relative('MovingBracket')
    a = math.radians(float(re.search(r'MovingBracket->SetRelativeRotation\(FRotator\(([^f]+)f', code).group(1)))
    pitch = np.array(((math.cos(a), 0, math.sin(a)), (0, 1, 0), (-math.sin(a), 0, math.cos(a))))
    # Test the swing with the bolt withdrawn and both bracket repair poses.
    hardware = np.concatenate((part('GatehouseBoltBar') + relative('BoltBar'),
                               part('GatehouseBoltKnob') + relative('BoltKnob'),
                               part('DoorRing') + relative('DoorRing'),
                               bracket + relative('FixedBracket'), bracket @ pitch + repair_pos,
                               bracket + (repair_pos[0], repair_pos[1], relative('BoltBar')[2])))
    return keeper, hardware


def run():
    fits, arris_origin = native_fit()
    authored = {entry['id']: entry for entry in json.loads((SOURCE / 'doors/doors.json').read_text())['doors']}
    doors = meshes(SOURCE / 'doors/Doors.glb')
    gate_scene, chapel_scene = scene('gatehouse'), scene('chapel')
    keeper, moving_hardware = latch()
    assert Surface(gate_scene).crosses(keeper), 'The fixed keeper does not seat into the jamb'
    gate_baseline = Surface(scene('gatehouse', include_legacy_keeper=True))
    chapel_surface = Surface(np.concatenate((chapel_scene, craft('ChapelArris') + arris_origin)))
    open_leaves = {}
    placements = 0
    for id_, (origin, closed, old_swing, pivot, scale, swing) in fits.items():
        entry = authored[id_]
        assert np.allclose(origin, entry['actorLocationCm']) and closed == entry['closedYawDeg'] and old_swing == entry['openYawDeltaDeg']
        leaf = doors['SM_AW_Door_' + id_]
        gate = id_ == 'gatehouse'
        baseline = gate_baseline if gate else chapel_surface
        assert baseline.crosses(transform(leaf, origin, closed + old_swing)), f'{id_}: expected source intersection was not reproduced'
        if gate:
            leaf = np.concatenate((leaf, craft('GatehouseOak'), craft('GatehousePins'), moving_hardware))
        stationary = Surface(np.concatenate((gate_scene, keeper))) if gate else chapel_surface
        steps = math.ceil(abs(swing) / .25)
        for angle in np.linspace(0, swing, steps + 1):
            placed = transform(leaf, pivot, closed + angle, scale)
            assert not stationary.crosses(placed), f'{id_} crosses fixed geometry at {angle:.2f} degrees'
            placements += 1
            if id_ == 'chapelFrontR':
                left = fits['chapelFrontL']
                other = transform(doors['SM_AW_Door_chapelFrontL'], left[3], left[1] + angle / swing * left[5], left[4])
                assert not Surface(other).crosses(placed), f'Chapel leaves cross at {angle:.2f} degrees'
        open_leaves[id_] = placed
        print(f'{id_}: clear at {steps + 1} sampled angles through {swing:g}°')

    day = (ROOT / 'Source/AshenSim/Public/AshDay.h').read_text()
    radius = float(re.search(r'PlayerRadius\s*=\s*([^;]+)', day).group(1)) * 100
    assert open_leaves['gatehouse'][..., 0].max() < -radius
    assert open_leaves['chapelFrontR'][..., 1].max() < -1650 - radius
    assert open_leaves['chapelFrontL'][..., 1].min() > -1650 + radius
    print(f'{placements} poses. Fully open leaves clear the {2 * radius:g} cm centered player lane.')


if __name__ == '__main__':
    run()
