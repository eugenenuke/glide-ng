#!/usr/bin/env python3
"""Headless stdlib-only unit tests for scripts/apply_catalog_patch.py (CatalogPatchToolTests)."""

from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest


REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT_PATH = REPO_ROOT / "scripts" / "apply_catalog_patch.py"
CATALOG_DIR = REPO_ROOT / "docs" / "catalog"
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import apply_catalog_patch as acp  # noqa: E402


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _make_synthetic_spec(
    *,
    orig_data: bytes,
    patch_offset: int,
    orig_slice: bytes,
    patch_slice: bytes,
    spec_id: str = "demo-game/sample-fix",
    target: str = "DEMO.EXE",
    extra_variants: list[dict] | None = None,
) -> tuple[dict, bytes]:
    assert orig_data[patch_offset : patch_offset + len(orig_slice)] == orig_slice
    patched_buf = bytearray(orig_data)
    patched_buf[patch_offset : patch_offset + len(patch_slice)] = patch_slice
    patched_data = bytes(patched_buf)

    variants = [
        {
            "name": "Variant A",
            "target": target,
            "expected_size": len(orig_data),
            "orig_sha256": _sha256(orig_data),
            "patched_sha256": _sha256(patched_data),
            "hunks": [
                {
                    "offset": f"0x{patch_offset:x}",
                    "orig": orig_slice.hex(),
                    "patch": patch_slice.hex(),
                    "comment": "synthetic test hunk",
                }
            ],
        }
    ]
    if extra_variants:
        variants.extend(extra_variants)

    spec = {
        "schema_version": 1,
        "id": spec_id,
        "title": "Synthetic Test Patch",
        "category": "game-bugfix",
        "summary": "Unit test specification.",
        "variants": variants,
    }
    return spec, patched_data


class LiveCatalogSpecTests(unittest.TestCase):
    def test_discover_and_validate_all_catalog_specs(self) -> None:
        specs = acp.discover_catalog_specs(CATALOG_DIR)
        ids = set()
        for spec_path in specs:
            slug = spec_path.parent.parent.name
            expected_id = f"{slug}/{spec_path.stem}"
            loaded = acp.load_and_validate_spec(spec_path)
            self.assertEqual(loaded["id"], expected_id, f"ID mismatch in {spec_path}")
            ids.add(loaded["id"])

        self.assertIn("myth-the-fallen-lords/v15-3dfx-bank-table", ids)
        self.assertIn("nfs2-se/cdstream-noterm", ids)

    def test_cli_list_and_validate_live_specs(self) -> None:
        res_list = subprocess.run(
            [sys.executable, str(SCRIPT_PATH), "--list"],
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(res_list.returncode, 0, res_list.stderr)
        self.assertIn("myth-the-fallen-lords/v15-3dfx-bank-table", res_list.stdout)
        self.assertIn("nfs2-se/cdstream-noterm", res_list.stdout)

        specs = [str(p) for p in acp.discover_catalog_specs(CATALOG_DIR)]
        res_val = subprocess.run(
            [sys.executable, str(SCRIPT_PATH), "--validate", *specs],
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(res_val.returncode, 0, res_val.stderr)
        self.assertIn("[OK]", res_val.stdout)


class PatchLifecycleTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp_dir = Path(tempfile.mkdtemp(prefix="gng_patch_test_"))
        self.addCleanup(shutil.rmtree, self.tmp_dir, ignore_errors=True)

    def _write_spec_file(self, spec_obj: dict, rel: str = "spec.json") -> Path:
        path = self.tmp_dir / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(spec_obj, indent=2), encoding="utf-8")
        return path

    def test_apply_idempotent_check_dry_run_revert_and_permissions(self) -> None:
        orig_data = b"\x90" * 64 + b"\x0a\x00\x40\x00" + b"\xcc" * 60
        spec_obj, patched_data = _make_synthetic_spec(
            orig_data=orig_data,
            patch_offset=64,
            orig_slice=b"\x0a\x00\x40\x00",
            patch_slice=b"\x20\x00\x40\x00",
        )
        spec_path = self._write_spec_file(spec_obj)
        spec = acp.load_and_validate_spec(spec_path)

        exe = self.tmp_dir / "DEMO.EXE"
        exe.write_bytes(orig_data)
        exe.chmod(0o750)

        # CLI --check on original returns 2
        res_chk_orig = subprocess.run(
            [sys.executable, str(SCRIPT_PATH), "--check", str(spec_path), str(exe)],
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(res_chk_orig.returncode, 2, res_chk_orig.stderr)
        self.assertIn("[ORIGINAL]", res_chk_orig.stdout)

        # --dry-run does not mutate file or create .orig backup
        self.assertEqual(acp.apply_patch(spec, exe, dry_run=True), "DRY_RUN_PATCH")
        self.assertEqual(exe.read_bytes(), orig_data)
        backup = self.tmp_dir / "DEMO.EXE.orig"
        self.assertFalse(backup.exists())

        # Apply patch -> creates .orig and updates bytes + preserves mode
        self.assertEqual(acp.apply_patch(spec, exe), "PATCHED")
        self.assertEqual(exe.read_bytes(), patched_data)
        self.assertEqual(backup.read_bytes(), orig_data)
        self.assertEqual(stat.S_IMODE(exe.stat().st_mode), 0o750)

        # Sentinel in backup must not be clobbered on idempotent re-apply
        backup.write_bytes(b"SENTINEL_BACKUP")
        self.assertEqual(acp.apply_patch(spec, exe), "ALREADY_PATCHED")
        self.assertEqual(backup.read_bytes(), b"SENTINEL_BACKUP")

        # CLI --check on patched returns 0
        res_chk_pat = subprocess.run(
            [sys.executable, str(SCRIPT_PATH), "--check", str(spec_path), str(exe)],
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(res_chk_pat.returncode, 0, res_chk_pat.stderr)
        self.assertIn("[PATCHED]", res_chk_pat.stdout)

        # Dry-run revert leaves patched file untouched
        self.assertEqual(acp.revert_patch(spec, exe, dry_run=True), "DRY_RUN_REVERT")
        self.assertEqual(exe.read_bytes(), patched_data)

        # Real revert restores original bytes and preserves mode, then idempotent re-revert
        self.assertEqual(acp.revert_patch(spec, exe), "REVERTED")
        self.assertEqual(exe.read_bytes(), orig_data)
        self.assertEqual(stat.S_IMODE(exe.stat().st_mode), 0o750)
        self.assertEqual(acp.revert_patch(spec, exe), "ALREADY_ORIGINAL")

    def test_no_backup_flag_via_cli(self) -> None:
        orig_data = b"AAAABBBBCCCC"
        spec_obj, patched_data = _make_synthetic_spec(
            orig_data=orig_data,
            patch_offset=4,
            orig_slice=b"BBBB",
            patch_slice=b"ZZZZ",
        )
        spec_path = self._write_spec_file(spec_obj)
        exe = self.tmp_dir / "DEMO.EXE"
        exe.write_bytes(orig_data)

        res = subprocess.run(
            [sys.executable, str(SCRIPT_PATH), "--no-backup", str(spec_path), str(exe)],
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertEqual(exe.read_bytes(), patched_data)
        self.assertFalse((self.tmp_dir / "DEMO.EXE.orig").exists())

    def test_case_insensitive_directory_target_and_shorthand_resolution(self) -> None:
        orig_data = b"\x00\x11\x22\x33\x44\x55\x66\x77"
        spec_obj, patched_data = _make_synthetic_spec(
            orig_data=orig_data,
            patch_offset=2,
            orig_slice=b"\x22\x33",
            patch_slice=b"\xaa\xbb",
            spec_id="my-title/my-fix",
            target="GameMain.EXE",
        )
        cat_dir = self.tmp_dir / "catalog"
        spec_path = cat_dir / "games" / "my-title" / "patches" / "my-fix.json"
        spec_path.parent.mkdir(parents=True, exist_ok=True)
        spec_path.write_text(json.dumps(spec_obj), encoding="utf-8")

        game_dir = self.tmp_dir / "game"
        game_dir.mkdir()
        exe_lower = game_dir / "gamemain.exe"
        exe_lower.write_bytes(orig_data)

        self.assertEqual(
            acp.resolve_spec_path("my-title/my-fix", catalog_dir=cat_dir), spec_path
        )
        self.assertEqual(
            acp.resolve_spec_path("my-title/my-fix.json", catalog_dir=cat_dir), spec_path
        )

        # CLI accepts <slug>/<name> shorthand and directory TARGET
        res = subprocess.run(
            [
                sys.executable,
                str(SCRIPT_PATH),
                "--catalog-dir",
                str(cat_dir),
                "my-title/my-fix",
                str(game_dir),
            ],
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertEqual(exe_lower.read_bytes(), patched_data)

    def test_multi_variant_selection(self) -> None:
        v1_orig = b"V1_HEAD_OLD1_TAIL"
        v2_orig = b"V2_DIFFERENT_LEN_OLD2_END"
        v2_patched = b"V2_DIFFERENT_LEN_NEW2_END"
        v2_variant = {
            "name": "Variant B (v1.1)",
            "target": "GAME11.EXE",
            "expected_size": len(v2_orig),
            "orig_sha256": _sha256(v2_orig),
            "patched_sha256": _sha256(v2_patched),
            "hunks": [
                {
                    "offset": 17,
                    "orig": b"OLD2".hex(),
                    "patch": b"NEW2".hex(),
                }
            ],
        }
        spec_obj, _ = _make_synthetic_spec(
            orig_data=v1_orig,
            patch_offset=8,
            orig_slice=b"OLD1",
            patch_slice=b"NEW1",
            target="GAME10.EXE",
            extra_variants=[v2_variant],
        )
        spec_path = self._write_spec_file(spec_obj)
        spec = acp.load_and_validate_spec(spec_path)

        exe2 = self.tmp_dir / "GAME11.EXE"
        exe2.write_bytes(v2_orig)
        status, matched, _, _ = acp.inspect_target(spec, exe2)
        self.assertEqual(status, "ORIGINAL")
        self.assertIsNotNone(matched)
        assert matched is not None
        self.assertEqual(matched["name"], "Variant B (v1.1)")
        self.assertEqual(acp.apply_patch(spec, exe2), "PATCHED")
        self.assertEqual(exe2.read_bytes(), v2_patched)

    def test_negative_target_mismatches(self) -> None:
        orig_data = b"ABCDEFGH12345678"
        spec_obj, _ = _make_synthetic_spec(
            orig_data=orig_data,
            patch_offset=4,
            orig_slice=b"EFGH",
            patch_slice=b"WXYZ",
        )
        spec_path = self._write_spec_file(spec_obj)
        spec = acp.load_and_validate_spec(spec_path)

        # Wrong size
        wrong_size = self.tmp_dir / "wrong_size.exe"
        wrong_size.write_bytes(orig_data + b"\x00")
        with self.assertRaises(ValueError):
            acp.apply_patch(spec, wrong_size)

        # Right size, wrong SHA-256
        wrong_sha = self.tmp_dir / "wrong_sha.exe"
        wrong_sha.write_bytes(b"X" + orig_data[1:])
        res_chk = subprocess.run(
            [sys.executable, str(SCRIPT_PATH), "--check", str(spec_path), str(wrong_sha)],
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(res_chk.returncode, 1)
        self.assertIn("[MISMATCH]", res_chk.stderr)

        # Crafted spec where SHA-256 matches file, but hunk orig bytes mismatch file bytes
        crafted_spec = json.loads(json.dumps(spec_obj))
        crafted_spec["variants"][0]["hunks"][0]["orig"] = b"ZZZZ".hex()
        crafted_spec_obj = acp.load_and_validate_spec(
            self._write_spec_file(crafted_spec, "crafted.json")
        )
        good_file = self.tmp_dir / "good.exe"
        good_file.write_bytes(orig_data)
        status, variant, _, _ = acp.inspect_target(crafted_spec_obj, good_file)
        self.assertEqual(status, "MISMATCH")
        self.assertIsNone(variant)

    def test_negative_schema_validation(self) -> None:
        base_orig = b"\x00" * 32
        base_spec, _ = _make_synthetic_spec(
            orig_data=base_orig,
            patch_offset=8,
            orig_slice=b"\x00\x00\x00\x00",
            patch_slice=b"\x01\x02\x03\x04",
        )

        def assert_bad(mutator, label: str) -> None:
            bad = json.loads(json.dumps(base_spec))
            mutator(bad)
            p = self._write_spec_file(bad, f"bad_{label}.json")
            with self.assertRaises(ValueError, msg=f"Expected failure for {label}"):
                acp.load_and_validate_spec(p)

        # Overlapping hunks: [8, 12) and [11, 13)
        assert_bad(
            lambda s: s["variants"][0]["hunks"].append(
                {"offset": "0xb", "orig": "0000", "patch": "1111"}
            ),
            "overlapping_hunks",
        )
        # Out-of-bounds offset
        assert_bad(
            lambda s: s["variants"][0]["hunks"].append(
                {"offset": 30, "orig": "000000", "patch": "111111"}
            ),
            "oob_offset",
        )
        # Unequal orig/patch length
        assert_bad(
            lambda s: s["variants"][0]["hunks"][0].__setitem__("patch", "0102"),
            "length_mismatch",
        )
        # Invalid hex
        assert_bad(
            lambda s: s["variants"][0]["hunks"][0].__setitem__("orig", "zzzz"),
            "invalid_hex",
        )
        # Identical orig and patch
        assert_bad(
            lambda s: s["variants"][0]["hunks"][0].__setitem__("patch", "00000000"),
            "identical_hunk",
        )
        # Boolean schema_version / expected_size / offset
        assert_bad(lambda s: s.__setitem__("schema_version", True), "bool_schema")
        assert_bad(
            lambda s: s["variants"][0].__setitem__("expected_size", True), "bool_size"
        )
        assert_bad(
            lambda s: s["variants"][0]["hunks"][0].__setitem__("offset", False),
            "bool_offset",
        )


if __name__ == "__main__":
    unittest.main()
