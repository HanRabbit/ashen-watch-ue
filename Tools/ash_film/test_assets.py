#!/usr/bin/env python3
"""No-UBT tests for the Ash film generator and committed artifacts."""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
import generate_assets as gen  # noqa: E402


def read_png(path: Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise AssertionError(f"not a PNG: {path}")
    pos = 8
    width = height = 0
    payload = bytearray()
    while pos < len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        kind = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width, height = struct.unpack(">II", chunk[:8])
        elif kind == b"IDAT":
            payload.extend(chunk)
        elif kind == b"IEND":
            break
    raw = zlib.decompress(bytes(payload))
    stride = width * 4
    rgba = bytearray()
    for y in range(height):
        offset = y * (stride + 1)
        if raw[offset] != 0:
            raise AssertionError(f"test decoder only supports filter 0: {path}")
        rgba.extend(raw[offset + 1 : offset + 1 + stride])
    return width, height, bytes(rgba)


class AshFilmAssetsTest(unittest.TestCase):
    def setUp(self) -> None:
        self.manifest = json.loads((ROOT / "generated/manifest.json").read_text(encoding="utf-8"))

    def test_manifest_hashes_and_dimensions(self) -> None:
        for group in ("lut16", "lut32"):
            for phase in gen.PHASES:
                record = self.manifest["assets"][group][phase]
                path = ROOT / "generated" / record["path"]
                self.assertTrue(path.is_file(), path)
                self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), record["sha256"])
                self.assertEqual(read_png(path)[:2], (record["width"], record["height"]))
        grain = self.manifest["assets"]["grain"]
        grain_path = ROOT / "generated" / grain["path"]
        self.assertEqual(hashlib.sha256(grain_path.read_bytes()).hexdigest(), grain["sha256"])
        self.assertEqual(read_png(grain_path)[:2], (256, 256))

    def test_lut16_is_exact_source_formula(self) -> None:
        expected = {
            "Morning": (71, 135, 200),
            "Day": (73, 134, 195),
            "Dusk": (71, 135, 198),
            "Night": (72, 135, 198),
        }
        for phase in gen.PHASES:
            width, height, rgba = read_png(ROOT / "generated/LUT16" / f"T_AshFilmLUT_{phase}.png")
            self.assertEqual((width, height), (256, 16))
            red, green, blue = 4, 8, 12
            index = (green * width + blue * 16 + red) * 4
            self.assertEqual(tuple(rgba[index : index + 3]), expected[phase])
            self.assertEqual(rgba[index + 3], 255)
            black = read_png(ROOT / "generated/LUT16" / f"T_AshFilmLUT_{phase}.png")[2][:3]
            self.assertEqual(tuple(black), (0, 0, 0), phase)

    def test_phase_presets_match_manifest(self) -> None:
        for phase in gen.PHASES:
            preset = gen.PRESETS[phase]
            manifest = self.manifest["presets"][phase]
            self.assertEqual(manifest["grade"]["saturation"], preset["sat"])
            self.assertEqual(manifest["grade"]["contrast"], preset["contrast"])
            self.assertEqual(manifest["grade"]["shadowTint"], f"#{preset['tintS']:06X}")
            self.assertEqual(manifest["grade"]["highlightTint"], f"#{preset['tintH']:06X}")
            self.assertEqual(manifest["bloom"]["intensity"], preset["bloom"])
            self.assertEqual(manifest["vignette"], preset["vignette"])
            self.assertEqual(manifest["grain"], preset["grain"])

    def test_quality_profiles_match_source_budgets(self) -> None:
        cinematic = self.manifest["quality"]["Cinematic"]
        high = self.manifest["quality"]["High"]
        low = self.manifest["quality"]["Low"]
        self.assertTrue(cinematic["screenSpaceReflections"])
        self.assertFalse(high["screenSpaceReflections"])
        self.assertEqual((cinematic["ssrGlossySteps"], cinematic["ssrRoughSteps"]), (44, 24))
        self.assertEqual(cinematic["ssrMaxStride"], 12)
        self.assertEqual(cinematic["ssrRefineSteps"], 6)
        self.assertEqual((cinematic["volumeRaySteps"], high["volumeRaySteps"]), (32, 18))
        self.assertEqual((cinematic["volumeResolutionDivisor"], high["volumeResolutionDivisor"]), (2, 3))
        self.assertEqual((cinematic["keyShadowMapResolution"], high["keyShadowMapResolution"], low["keyShadowMapResolution"]), (2048, 2048, 1024))
        self.assertFalse(low["postProcessChain"])
        self.assertEqual((low["displayLongEdgeLimit"], low["displayShortEdgeLimit"]), (960, 540))
        self.assertEqual(low["settledShadowRefreshHz"], 5)

    def test_generation_is_deterministic(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ash-film-test-") as tmp:
            out = Path(tmp)
            source = gen.verify_source(gen.DEFAULT_SOURCE_ROOT)
            assets = {"lut16": {}, "lut32": {}, "grain": {}}
            for phase in gen.PHASES:
                for size, group, folder in ((32, "lut32", "LUT32"), (16, "lut16", "LUT16")):
                    width, height, pixels = gen.lut_rgba(size, gen.PRESETS[phase])
                    path = out / folder / f"T_AshFilmLUT{'32' if size == 32 else ''}_{phase}.png"
                    gen.write_png(path, width, height, pixels)
                    assets[group][phase] = {
                        "path": str(path.relative_to(out)),
                        "width": width,
                        "height": height,
                        "sha256": gen.digest(path),
                    }
            grain_path = out / "Textures/T_AshFilmGrain.png"
            gen.write_png(grain_path, gen.GRAIN_SIZE, gen.GRAIN_SIZE, gen.grain_rgba(gen.GRAIN_SIZE))
            assets["grain"] = {
                "path": str(grain_path.relative_to(out)),
                "width": gen.GRAIN_SIZE,
                "height": gen.GRAIN_SIZE,
                "sha256": gen.digest(grain_path),
            }
            manifest = gen.build_manifest(assets, source)
            committed = json.loads((ROOT / "generated/manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest, committed)
            for record in assets["lut16"].values():
                self.assertEqual((out / record["path"]).read_bytes(), (ROOT / "generated" / record["path"]).read_bytes())

    def test_importer_uses_ue_lut16_not_the_audit_lut32(self) -> None:
        text = (ROOT / "import_assets.py").read_text(encoding="utf-8")
        self.assertIn('manifest["assets"]["lut16"]', text)
        self.assertNotIn('manifest["assets"]["lut32"]', text)
        self.assertIn("TEXTUREGROUP_COLOR_LOOKUP_TABLE", text)
        self.assertIn("T_AshFilmGrain", text)

    def test_source_files_have_not_drifted(self) -> None:
        source = gen.verify_source(gen.DEFAULT_SOURCE_ROOT)
        for phase in gen.PHASES:
            parsed = source["parsedPresets"][phase]
            self.assertEqual(parsed["tintS"], gen.PRESETS[phase]["tintS"])
            self.assertEqual(parsed["tintH"], gen.PRESETS[phase]["tintH"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
