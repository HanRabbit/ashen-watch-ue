#!/usr/bin/env python3
"""Stage CC0 scan surfaces for the UE cinematic material generator.

This tool never imports Unreal assets. It copies the authored diffuse/normal
maps from the sibling Web renderer into SourceArt/cinematic_surfaces and packs
the separate AO + roughness maps into one linear ARM image (R=AO, G=roughness,
B=metallic). The UE generator imports these staged files into a scene-local
texture folder, so no original Content/Textures asset is overwritten.

The source Web textures are the same Poly Haven CC0 scans documented in
ashen-watch/public/textures/CREDITS.md. The staging step is deterministic:
running it twice produces byte-identical PNGs.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image, ImageChops

UE_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SOURCE = UE_ROOT.parent / 'ashen-watch' / 'public' / 'textures'
OUT_ROOT = UE_ROOT / 'SourceArt' / 'cinematic_surfaces'

# Only scan sets that are absent from Content/Textures and are required by the
# courtyard/chapel close-up pass. Existing 4K sets remain referenced in place.
SCANS = (
    'medieval_blocks_03',
    'stone_pavers',
    'rustic_stone_wall_02',
    'cobblestone_large_01',
    'worn_tile_floor',
    'weathered_planks',
    'wood_planks_dirt',
    'grey_roof_tiles',
)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def image_info(path: Path) -> dict[str, object]:
    with Image.open(path) as image:
        return {
            'sha256': sha256(path),
            'bytes': path.stat().st_size,
            'width': image.width,
            'height': image.height,
            'format': image.format,
        }


def pack_arm(ao_path: Path, rough_path: Path, out_path: Path) -> None:
    with Image.open(ao_path) as ao_image, Image.open(rough_path) as rough_image:
        ao = ao_image.convert('L')
        rough = rough_image.convert('L')
        if ao.size != rough.size:
            raise RuntimeError(f'ARM size mismatch: {ao_path} {ao.size} vs {rough_path} {rough.size}')
        black = Image.new('L', ao.size, 0)
        arm = Image.merge('RGB', (ao, rough, black))
        arm.save(out_path, format='PNG', optimize=True)


def validate_arm(ao_path: Path, rough_path: Path, arm_path: Path) -> None:
    with Image.open(ao_path) as ao_image, Image.open(rough_path) as rough_image, Image.open(arm_path) as arm_image:
        ao = ao_image.convert('L')
        rough = rough_image.convert('L')
        arm = arm_image.convert('RGB')
        if ao.size != rough.size or ao.size != arm.size:
            raise SystemExit(f'ARM dimension mismatch: {arm_path}')
        if ImageChops.difference(arm.getchannel('R'), ao).getbbox() is not None:
            raise SystemExit(f'ARM red/AO channel mismatch: {arm_path}')
        if ImageChops.difference(arm.getchannel('G'), rough).getbbox() is not None:
            raise SystemExit(f'ARM green/roughness channel mismatch: {arm_path}')
        if arm.getchannel('B').getextrema() != (0, 0):
            raise SystemExit(f'ARM blue/metallic channel is not zero: {arm_path}')


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--source', type=Path, default=DEFAULT_SOURCE)
    parser.add_argument('--check', action='store_true', help='verify staged files without writing')
    args = parser.parse_args()

    source = args.source.resolve()
    if not source.is_dir():
        raise SystemExit(f'Missing scan source directory: {source}')

    manifest: dict[str, object] = {
        'schema': 1,
        'license': 'CC0-1.0',
        'provenance': 'Poly Haven scans staged from ashen-watch/public/textures',
        'arm_channels': {'R': 'ambient occlusion', 'G': 'roughness', 'B': 'metallic (zero)'},
        'scans': {},
    }

    prepared: list[Path] = []
    for name in SCANS:
        source_paths = {
            'diff': source / f'{name}_diff.jpg',
            'nor': source / f'{name}_nor.jpg',
            'ao': source / f'{name}_ao.jpg',
            'rough': source / f'{name}_rough.jpg',
        }
        for role, path in source_paths.items():
            if not path.is_file():
                raise SystemExit(f'Missing {name} {role}: {path}')

        out_dir = OUT_ROOT / name
        out_dir.mkdir(parents=True, exist_ok=True)
        out_diff = out_dir / f'{name}_diff.jpg'
        out_nor = out_dir / f'{name}_nor.jpg'
        out_arm = out_dir / f'{name}_arm.png'

        if not args.check:
            out_diff.write_bytes(source_paths['diff'].read_bytes())
            out_nor.write_bytes(source_paths['nor'].read_bytes())
            pack_arm(source_paths['ao'], source_paths['rough'], out_arm)

        for path in (out_diff, out_nor, out_arm):
            if not path.is_file():
                raise SystemExit(f'Missing staged texture: {path}')
            prepared.append(path)
        validate_arm(source_paths['ao'], source_paths['rough'], out_arm)

        with Image.open(source_paths['diff']) as diff_image:
            width, height = diff_image.size
        manifest['scans'][name] = {
            'files': {
                'diff': {'name': out_diff.name, **image_info(out_diff)},
                'nor': {'name': out_nor.name, **image_info(out_nor)},
                'arm': {'name': out_arm.name, **image_info(out_arm)},
            },
            'source_files': {
                role: {'name': path.name, **image_info(path)}
                for role, path in source_paths.items()
            },
            'resolution': [width, height],
            'normal_convention': 'OpenGL (+Y); preserve authored green channel on import',
        }

    manifest_path = OUT_ROOT / 'manifest.json'
    payload = json.dumps(manifest, indent=2, sort_keys=True) + '\n'
    if args.check:
        if not manifest_path.is_file() or manifest_path.read_text() != payload:
            raise SystemExit('Manifest or staged files are stale; rerun without --check')
    else:
        manifest_path.write_text(payload)

    total_bytes = sum(path.stat().st_size for path in prepared)
    print(f'CINEMATIC_SURFACES_STAGED: {len(SCANS)} scan sets, {len(prepared)} files, {total_bytes} bytes')
    print(manifest_path)


if __name__ == '__main__':
    main()
