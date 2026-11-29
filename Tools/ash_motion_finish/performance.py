#!/usr/bin/env python3
"""Summarize packaged dust captures as JSON. Use --build old for a baseline-only run."""

import argparse
import configparser
import csv
import json
import math
import statistics
from pathlib import Path


DEFAULT_ROOT = Path(__file__).resolve().parents[2] / 'Saved/current-dust-perf'
WARM = slice(64, 140)
GROUPS = {
    'on': ('on-a', 'on-b'),
    'off': ('off-a', 'off-b'),
    '1080': ('1080',),
    'lit-gate-backlit': ('lit-gate-backlit',),
    'lit-west-air': ('lit-west-air',),
}
QUALITY = 2
RENDERER_PROFILE = {
    'GI': 1,
    'reflections': 1,
    'LumenGIAllow': 1,
    'LumenReflectionsAllow': 1,
    'VolumetricFog': 1,
    'ShadowQuality': 3,
    'AAQuality': 3,
    'ScreenPercentage': 100,
    'VSync': 0,
    'AntiAliasingMethod': 4,
}


def resolve_capture_root(path):
    """Accept either the capture directory or the Saved/current-dust-perf pointer file."""
    if path.is_file():
        target = path.read_text(encoding='utf-8-sig').strip()
        if not target:
            raise ValueError(f'empty capture pointer: {path}')
        path = path.parent / target
    return path.resolve(strict=True)


def read_renderer(path):
    settings = {}
    for line in path.read_text(encoding='utf-8-sig').splitlines():
        if not line.strip():
            continue
        key, sep, value = line.partition('=')
        key = key.strip()
        if not sep or not key or key in settings:
            raise ValueError(f'{path.name}: invalid or duplicate setting: {line!r}')
        settings[key] = value.strip()
    return settings


def read_samples(path, columns):
    with path.open(newline='', encoding='utf-8-sig') as stream:
        # UE writes profiler footer metadata that uses nonstandard CSV quoting.
        rows = csv.reader(stream)
        header = next(rows, [])
        for name in columns:
            if header.count(name) != 1:
                raise ValueError(f'{path.name}: expected exactly one {name!r} column')
        wall_col, gpu_col = (header.index(name) for name in columns)
        samples = []
        for row in rows:
            try:
                wall, gpu = float(row[wall_col]), float(row[gpu_col])
            except (IndexError, ValueError):
                # The UE profiler repeats the header and appends metadata after the frame rows.
                continue
            if math.isfinite(wall) and math.isfinite(gpu):
                samples.append((wall, gpu))
        return samples


def timings(values):
    ordered = sorted(values)
    count = len(ordered)
    return {
        'p50_ms': statistics.median(ordered),
        'p95_ms': ordered[math.ceil(.95 * count) - 1],
        'p99_ms': ordered[math.ceil(.99 * count) - 1],
        'max_ms': ordered[-1],
        'over_50_ms': sum(value > 50 for value in ordered),
        'over_100_ms': sum(value > 100 for value in ordered),
    }


def summarize(samples):
    wall, gpu = zip(*samples) if samples else ((), ())
    return {
        'samples': len(samples),
        'wall': timings(wall) if wall else None,
        'gpu': timings(gpu) if gpu else None,
    }


def read_run(directory, label):
    lit = label.startswith('lit-')
    viewport = '1920x1080' if label == '1080' else '1280x720'
    filename = 'geometry-residency.csv' if lit else 'frames.csv'
    columns = ('FrameTime', 'GPUTime') if lit else ('wall_ms', 'gpu_ms')
    result = {
        'path': str(directory), 'csv': filename, 'result': None, 'pass': False,
        'viewport': None, 'viewport_ok': False, 'quality': None, 'quality_ok': False,
        'renderer': {}, 'numeric_rows': 0, 'has_data': False, 'errors': [],
    }
    errors = result['errors']
    try:
        result['result'] = (directory / 'result.txt').read_text(encoding='utf-8-sig').strip()
        result['pass'] = result['result'].startswith('PASS ')
        if not result['pass']:
            errors.append(f"result.txt: expected PASS, got {result['result']!r}")
    except (OSError, ValueError) as exc:
        errors.append(str(exc))
    try:
        renderer = read_renderer(directory / 'renderer.txt')
        result['renderer'] = renderer
        result['viewport'] = renderer.get('viewport')
        result['viewport_ok'] = result['viewport'] == viewport
        if not result['viewport_ok']:
            errors.append(f"viewport: expected {viewport}, got {result['viewport']!r}")
    except (OSError, ValueError) as exc:
        errors.append(str(exc))
    quality_errors = []
    try:
        profile = configparser.ConfigParser(interpolation=None)
        with (directory / 'profile/preferences.ini').open(encoding='utf-8-sig') as stream:
            profile.read_file(stream)
        result['quality'] = profile.getint('AshenWatch.User', 'Quality')
        if result['quality'] != QUALITY:
            quality_errors.append(f"Quality: expected {QUALITY}, got {result['quality']}")
    except (OSError, ValueError, configparser.Error) as exc:
        quality_errors.append(str(exc))
    if result['renderer']:
        for key, expected in RENDERER_PROFILE.items():
            actual = result['renderer'].get(key)
            try:
                matches = float(actual) == expected
            except (TypeError, ValueError):
                matches = False
            if not matches:
                quality_errors.append(f'{key}: expected {expected}, got {actual!r}')
    result['quality_ok'] = bool(result['renderer']) and not quality_errors
    errors.extend(quality_errors)

    samples = []
    try:
        rows = read_samples(directory / filename, columns)
        result['numeric_rows'] = len(rows)
        samples = rows[WARM] if lit else rows
        result['has_data'] = bool(samples)
        if lit and len(rows) < WARM.stop:
            errors.append(f'{filename}: expected at least {WARM.stop} numeric frame pairs, got {len(rows)}')
        elif not samples:
            errors.append(f'{filename}: no numeric frame pairs')
        if any(wall <= 0 or gpu <= 0 for wall, gpu in samples):
            errors.append(f'{filename}: non-positive wall or GPU timing in selected frames')
    except (OSError, ValueError, csv.Error) as exc:
        errors.append(str(exc))

    result['ok'] = not errors
    result.update(summarize(samples))
    return result, samples


def build_report(root, builds):
    report = {
        'capture_root': str(root),
        'warm_numeric_slice': [WARM.start, WARM.stop],
        'percentiles': 'median for P50, nearest rank for P95/P99',
        'runs': {},
        'combined': {},
    }
    for build in builds:
        report['combined'][build] = {}
        for group, labels in GROUPS.items():
            members = [f'{build}-{label}' for label in labels]
            combined = []
            for label, name in zip(labels, members):
                run, samples = read_run(root / name, label)
                report['runs'][name] = run
                combined.extend(samples)
            ok = all(report['runs'][name]['ok'] for name in members)
            report['combined'][build][group] = {
                'runs': members, 'ok': ok, **summarize(combined if ok else []),
            }
    report['total_samples'] = sum(run['samples'] for run in report['runs'].values())
    report['ok'] = all(run['ok'] for run in report['runs'].values())
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('path', nargs='?', type=Path, default=DEFAULT_ROOT,
                        help='capture directory or pointer file (default: Saved/current-dust-perf)')
    parser.add_argument('--build', choices=('old', 'new', 'both'), default='both')
    args = parser.parse_args()
    try:
        root = resolve_capture_root(args.path)
        if not root.is_dir():
            raise ValueError(f'capture root is not a directory: {root}')
    except (OSError, ValueError) as exc:
        print(json.dumps({'ok': False, 'errors': [str(exc)]}, indent=2))
        return 1
    builds = ('old', 'new') if args.build == 'both' else (args.build,)
    report = build_report(root, builds)
    print(json.dumps(report, indent=2, allow_nan=False))
    return 0 if report['ok'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
