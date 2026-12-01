#!/usr/bin/env python3
"""Opt-in declarative binary patcher for glide-ng compatibility catalog specs.

Reads SHA-256-verified JSON patch specifications from
docs/catalog/games/<slug>/patches/<name>.json using Python 3.8+ standard
library modules only.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import sys
import tempfile
from typing import Any


_SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
_HEX_RE = re.compile(r"^[0-9a-fA-F]+$")


def default_catalog_dir() -> Path:
    """Return the repository's docs/catalog directory relative to this script."""
    return Path(__file__).resolve().parents[1] / "docs" / "catalog"


def parse_offset(val: Any) -> int:
    """Parse a non-negative integer or 0x-prefixed hex offset."""
    if isinstance(val, bool):
        raise ValueError(f"Offset cannot be a boolean: {val!r}")
    if isinstance(val, int):
        offset = val
    elif isinstance(val, str):
        text = val.strip()
        if not re.fullmatch(r"0[xX][0-9a-fA-F]+", text):
            raise ValueError(
                f"String offset must use 0x-prefixed hexadecimal notation: {val!r}"
            )
        offset = int(text, 16)
    else:
        raise ValueError(f"Offset must be an int or 0x-hex string, got {type(val).__name__}")

    if offset < 0:
        raise ValueError(f"Offset must be non-negative: {offset}")
    return offset


def parse_hex_bytes(val: Any) -> bytes:
    """Parse a non-empty whitespace-tolerant hexadecimal byte string."""
    if not isinstance(val, str):
        raise ValueError(f"Hex byte string expected, got {type(val).__name__}")
    compact = "".join(val.split())
    if not compact:
        raise ValueError("Hex byte string must not be empty")
    if len(compact) % 2 != 0 or not _HEX_RE.match(compact):
        raise ValueError(f"Invalid hexadecimal byte sequence: {val!r}")
    return bytes.fromhex(compact)


def _require_nonempty_str(obj: dict[str, Any], key: str, ctx: str) -> str:
    val = obj.get(key)
    if not isinstance(val, str) or not val.strip():
        raise ValueError(f"{ctx}: '{key}' must be a non-empty string")
    return val


def _require_sha256(obj: dict[str, Any], key: str, ctx: str) -> str:
    val = obj.get(key)
    if not isinstance(val, str) or not _SHA256_RE.match(val):
        raise ValueError(
            f"{ctx}: '{key}' must be a 64-character lowercase hex SHA-256 string"
        )
    return val


def load_and_validate_spec(spec_path: Path) -> dict[str, Any]:
    """Load, validate, and normalize a schema v1 binary patch JSON specification."""
    try:
        raw_text = spec_path.read_text(encoding="utf-8")
    except OSError as exc:
        raise ValueError(f"Failed to read spec '{spec_path}': {exc}") from exc

    try:
        spec = json.loads(raw_text)
    except json.JSONDecodeError as exc:
        raise ValueError(f"Invalid JSON in '{spec_path}': {exc}") from exc

    if not isinstance(spec, dict):
        raise ValueError(f"{spec_path}: top-level JSON value must be an object")

    schema_ver = spec.get("schema_version")
    if isinstance(schema_ver, bool) or schema_ver != 1:
        raise ValueError(f"{spec_path}: 'schema_version' must be integer 1")

    for field in ("id", "title", "category", "summary"):
        _require_nonempty_str(spec, field, str(spec_path))

    if "notes" in spec and not isinstance(spec["notes"], str):
        raise ValueError(f"{spec_path}: optional 'notes' field must be a string")

    variants = spec.get("variants")
    if not isinstance(variants, list) or not variants:
        raise ValueError(f"{spec_path}: 'variants' must be a non-empty array")

    normalized_variants: list[dict[str, Any]] = []
    for v_idx, variant in enumerate(variants):
        v_ctx = f"{spec_path} variant[{v_idx}]"
        if not isinstance(variant, dict):
            raise ValueError(f"{v_ctx}: entry must be an object")

        v_name = _require_nonempty_str(variant, "name", v_ctx)
        v_target = _require_nonempty_str(variant, "target", v_ctx)
        if "/" in v_target or "\\" in v_target:
            raise ValueError(
                f"{v_ctx}: 'target' must be a bare filename without directory separators: {v_target!r}"
            )

        expected_size = variant.get("expected_size")
        if isinstance(expected_size, bool) or not isinstance(expected_size, int) or expected_size <= 0:
            raise ValueError(f"{v_ctx}: 'expected_size' must be a positive integer")

        orig_sha = _require_sha256(variant, "orig_sha256", v_ctx)
        patched_sha = _require_sha256(variant, "patched_sha256", v_ctx)
        if orig_sha == patched_sha:
            raise ValueError(
                f"{v_ctx}: 'orig_sha256' and 'patched_sha256' must differ"
            )

        hunks = variant.get("hunks")
        if not isinstance(hunks, list) or not hunks:
            raise ValueError(f"{v_ctx}: 'hunks' must be a non-empty array")

        ranges: list[tuple[int, int, int]] = []
        normalized_hunks: list[dict[str, Any]] = []
        for h_idx, hunk in enumerate(hunks):
            h_ctx = f"{v_ctx} hunk[{h_idx}]"
            if not isinstance(hunk, dict):
                raise ValueError(f"{h_ctx}: entry must be an object")
            if "offset" not in hunk:
                raise ValueError(f"{h_ctx}: missing 'offset'")
            offset = parse_offset(hunk["offset"])

            if "orig" not in hunk or "patch" not in hunk:
                raise ValueError(f"{h_ctx}: must define both 'orig' and 'patch'")
            orig_bytes = parse_hex_bytes(hunk["orig"])
            patch_bytes = parse_hex_bytes(hunk["patch"])
            if len(orig_bytes) != len(patch_bytes):
                raise ValueError(
                    f"{h_ctx}: byte length mismatch ('orig'={len(orig_bytes)}, 'patch'={len(patch_bytes)})"
                )
            if orig_bytes == patch_bytes:
                raise ValueError(f"{h_ctx}: 'orig' and 'patch' bytes are identical")
            if offset + len(orig_bytes) > expected_size:
                raise ValueError(
                    f"{h_ctx}: range [0x{offset:x}, 0x{offset + len(orig_bytes):x}) exceeds expected_size ({expected_size})"
                )
            if "comment" in hunk and not isinstance(hunk["comment"], str):
                raise ValueError(f"{h_ctx}: optional 'comment' must be a string")

            ranges.append((offset, offset + len(orig_bytes), h_idx))
            norm_hunk = dict(hunk)
            norm_hunk["_offset"] = offset
            norm_hunk["_orig_bytes"] = orig_bytes
            norm_hunk["_patch_bytes"] = patch_bytes
            normalized_hunks.append(norm_hunk)

        ranges.sort(key=lambda r: (r[0], r[1]))
        for i in range(1, len(ranges)):
            prev_s, prev_e, prev_i = ranges[i - 1]
            cur_s, cur_e, cur_i = ranges[i]
            if cur_s < prev_e:
                raise ValueError(
                    f"{v_ctx}: hunk[{prev_i}] [0x{prev_s:x}, 0x{prev_e:x}) overlaps "
                    f"hunk[{cur_i}] [0x{cur_s:x}, 0x{cur_e:x})"
                )

        norm_v = dict(variant)
        norm_v["name"] = v_name
        norm_v["target"] = v_target
        norm_v["_hunks"] = normalized_hunks
        normalized_variants.append(norm_v)

    norm_spec = dict(spec)
    norm_spec["_variants"] = normalized_variants
    norm_spec["_spec_path"] = spec_path
    return norm_spec


def resolve_spec_path(spec_arg: str, catalog_dir: Path | None = None) -> Path:
    """Resolve a file path or '<slug>/<name>' shorthand to a spec JSON path."""
    direct = Path(spec_arg)
    if direct.is_file():
        return direct

    cat = catalog_dir if catalog_dir is not None else default_catalog_dir()
    shorthand = spec_arg[:-5] if spec_arg.endswith(".json") else spec_arg
    parts = shorthand.split("/")
    if len(parts) == 2 and all(parts) and ".." not in parts and "." not in parts:
        slug, name = parts
        candidate = cat / "games" / slug / "patches" / f"{name}.json"
        if candidate.is_file():
            return candidate
        raise FileNotFoundError(
            f"Patch spec '{spec_arg}' not found at '{direct}' or '{candidate}'"
        )

    raise FileNotFoundError(f"Patch spec not found: '{spec_arg}'")


def resolve_target_file(target_arg: Path, variant_targets: list[str]) -> Path:
    """Resolve TARGET path, performing case-insensitive lookup if TARGET is a directory."""
    if target_arg.is_file():
        return target_arg
    if not target_arg.exists():
        raise FileNotFoundError(f"Target path does not exist: '{target_arg}'")
    if not target_arg.is_dir():
        raise ValueError(f"Target path is neither a regular file nor directory: '{target_arg}'")

    want_lower = {name.lower() for name in variant_targets}
    matches = sorted(
        entry
        for entry in target_arg.iterdir()
        if entry.is_file() and entry.name.lower() in want_lower
    )
    if not matches:
        expected = ", ".join(dict.fromkeys(variant_targets))
        raise FileNotFoundError(
            f"No target matching ({expected}) found inside directory '{target_arg}'"
        )
    if len(matches) > 1:
        names = ", ".join(m.name for m in matches)
        raise ValueError(
            f"Ambiguous targets inside '{target_arg}' ({names}); pass an explicit file path"
        )
    return matches[0]


def inspect_target(
    spec: dict[str, Any], target_file: Path
) -> tuple[str, dict[str, Any] | None, int, str]:
    """Inspect target_file against spec variants -> (status, variant, size, sha256)."""
    data = target_file.read_bytes()
    file_size = len(data)
    digest = hashlib.sha256(data).hexdigest()

    for variant in spec["_variants"]:
        if file_size != variant["expected_size"]:
            continue

        if digest == variant["orig_sha256"]:
            if all(
                data[h["_offset"] : h["_offset"] + len(h["_orig_bytes"])] == h["_orig_bytes"]
                for h in variant["_hunks"]
            ):
                return ("ORIGINAL", variant, file_size, digest)

        if digest == variant["patched_sha256"]:
            if all(
                data[h["_offset"] : h["_offset"] + len(h["_patch_bytes"])] == h["_patch_bytes"]
                for h in variant["_hunks"]
            ):
                return ("PATCHED", variant, file_size, digest)

    return ("MISMATCH", None, file_size, digest)


def _atomic_write_preserving_mode(target_file: Path, payload: bytes) -> None:
    mode = stat.S_IMODE(target_file.stat().st_mode)
    tmp_path: str | None = None
    try:
        with tempfile.NamedTemporaryFile(
            dir=target_file.parent,
            prefix=f".{target_file.name}.",
            suffix=".tmp",
            delete=False,
        ) as tmp:
            tmp_path = tmp.name
            tmp.write(payload)
            tmp.flush()
            os.fsync(tmp.fileno())
        os.chmod(tmp_path, mode)
        os.replace(tmp_path, target_file)
    except Exception:
        if tmp_path is not None and os.path.exists(tmp_path):
            try:
                os.unlink(tmp_path)
            except OSError:
                pass
        raise


def apply_patch(
    spec: dict[str, Any],
    target_file: Path,
    *,
    dry_run: bool = False,
    backup: bool = True,
    backup_ext: str = ".orig",
) -> str:
    """Apply patch spec atomically to target_file if ORIGINAL; no-op if already PATCHED."""
    status, variant, file_size, digest = inspect_target(spec, target_file)
    if status == "PATCHED":
        return "ALREADY_PATCHED"
    if status != "ORIGINAL" or variant is None:
        raise ValueError(
            f"Target '{target_file}' does not match any supported variant in '{spec['id']}' "
            f"(size={file_size}, sha256={digest})"
        )

    buf = bytearray(target_file.read_bytes())
    for h in variant["_hunks"]:
        off = h["_offset"]
        orig_b = h["_orig_bytes"]
        patch_b = h["_patch_bytes"]
        if buf[off : off + len(orig_b)] != orig_b:
            raise ValueError(f"Hunk byte verification failed at offset 0x{off:x}")
        buf[off : off + len(patch_b)] = patch_b

    out_bytes = bytes(buf)
    out_sha = hashlib.sha256(out_bytes).hexdigest()
    if out_sha != variant["patched_sha256"]:
        raise ValueError(
            f"Post-patch SHA-256 mismatch: expected {variant['patched_sha256']}, got {out_sha}"
        )

    if dry_run:
        return "DRY_RUN_PATCH"

    if backup:
        backup_path = target_file.with_name(f"{target_file.name}{backup_ext}")
        if not backup_path.exists():
            shutil.copy2(target_file, backup_path)

    _atomic_write_preserving_mode(target_file, out_bytes)
    return "PATCHED"


def revert_patch(
    spec: dict[str, Any], target_file: Path, *, dry_run: bool = False
) -> str:
    """Revert target_file back to ORIGINAL if PATCHED; no-op if already ORIGINAL."""
    status, variant, file_size, digest = inspect_target(spec, target_file)
    if status == "ORIGINAL":
        return "ALREADY_ORIGINAL"
    if status != "PATCHED" or variant is None:
        raise ValueError(
            f"Target '{target_file}' does not match any supported variant in '{spec['id']}' "
            f"(size={file_size}, sha256={digest})"
        )

    buf = bytearray(target_file.read_bytes())
    for h in variant["_hunks"]:
        off = h["_offset"]
        orig_b = h["_orig_bytes"]
        patch_b = h["_patch_bytes"]
        if buf[off : off + len(patch_b)] != patch_b:
            raise ValueError(f"Patched hunk verification failed at offset 0x{off:x}")
        buf[off : off + len(orig_b)] = orig_b

    out_bytes = bytes(buf)
    out_sha = hashlib.sha256(out_bytes).hexdigest()
    if out_sha != variant["orig_sha256"]:
        raise ValueError(
            f"Post-revert SHA-256 mismatch: expected {variant['orig_sha256']}, got {out_sha}"
        )

    if dry_run:
        return "DRY_RUN_REVERT"

    _atomic_write_preserving_mode(target_file, out_bytes)
    return "REVERTED"


def discover_catalog_specs(catalog_dir: Path) -> list[Path]:
    """Return sorted paths to all docs/catalog/games/*/patches/*.json specs."""
    games_dir = catalog_dir / "games"
    if not games_dir.is_dir():
        return []
    return sorted(p for p in games_dir.glob("*/patches/*.json") if p.is_file())


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Verify and apply opt-in SHA-256-guarded binary compatibility patches "
            "from docs/catalog/games/*/patches/*.json."
        )
    )
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument(
        "--check",
        action="store_true",
        help="Inspect TARGET status without modifying files (exit 0=patched, 2=original, 1=mismatch/error).",
    )
    mode.add_argument(
        "--revert",
        action="store_true",
        help="Revert TARGET from patched bytes back to the verified original binary.",
    )
    mode.add_argument(
        "--validate",
        action="store_true",
        help="Validate one or more SPEC JSON files (paths or <slug>/<name> shorthands).",
    )
    mode.add_argument(
        "--list",
        action="store_true",
        help="Discover, validate, and list all catalog binary patch specs.",
    )

    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Verify and preview apply/revert without writing backups or target files.",
    )
    parser.add_argument(
        "--no-backup",
        action="store_true",
        help="Skip creating a <target><ext> backup before patching.",
    )
    parser.add_argument(
        "--backup-ext",
        default=".orig",
        help="Backup filename suffix created on first apply (default: .orig).",
    )
    parser.add_argument(
        "--catalog-dir",
        type=Path,
        default=None,
        help="Override docs/catalog root used for --list and <slug>/<name> lookups.",
    )
    parser.add_argument(
        "args",
        nargs="*",
        help="With default/--check/--revert: SPEC TARGET. With --validate: SPEC [SPEC ...].",
    )
    return parser


def _cmd_list(catalog_dir: Path) -> int:
    specs = discover_catalog_specs(catalog_dir)
    if not specs:
        print(f"No patch specs found under '{catalog_dir / 'games'}'.")
        return 0

    exit_code = 0
    for spec_path in specs:
        try:
            spec = load_and_validate_spec(spec_path)
        except ValueError as exc:
            print(f"[INVALID] {spec_path}: {exc}", file=sys.stderr)
            exit_code = 1
            continue
        targets = ", ".join(dict.fromkeys(v["target"] for v in spec["_variants"]))
        print(f"{spec['id']}  [{spec['category']}]  targets={targets}  {spec['title']}")
    return exit_code


def _cmd_validate(spec_args: list[str], catalog_dir: Path) -> int:
    if not spec_args:
        print("Error: --validate requires at least one SPEC argument.", file=sys.stderr)
        return 1

    exit_code = 0
    for spec_arg in spec_args:
        try:
            spec_path = resolve_spec_path(spec_arg, catalog_dir=catalog_dir)
            spec = load_and_validate_spec(spec_path)
            print(f"[OK] {spec['id']} ({len(spec['_variants'])} variant(s)): {spec_path}")
        except (FileNotFoundError, ValueError) as exc:
            print(f"[ERROR] {spec_arg}: {exc}", file=sys.stderr)
            exit_code = 1
    return exit_code


def main(argv: list[str] | None = None) -> int:
    parser = _build_parser()
    ns = parser.parse_args(argv)
    catalog_dir = ns.catalog_dir if ns.catalog_dir is not None else default_catalog_dir()

    if ns.list:
        if ns.args:
            print("Error: --list does not accept positional arguments.", file=sys.stderr)
            return 1
        return _cmd_list(catalog_dir)

    if ns.validate:
        return _cmd_validate(ns.args, catalog_dir)

    if len(ns.args) != 2:
        parser.print_usage(sys.stderr)
        print("Error: expected SPEC and TARGET arguments.", file=sys.stderr)
        return 1

    spec_arg, target_str = ns.args
    if not ns.backup_ext:
        print("Error: --backup-ext must not be empty.", file=sys.stderr)
        return 1

    try:
        spec_path = resolve_spec_path(spec_arg, catalog_dir=catalog_dir)
        spec = load_and_validate_spec(spec_path)
        target_file = resolve_target_file(
            Path(target_str), [v["target"] for v in spec["_variants"]]
        )
    except (FileNotFoundError, ValueError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1

    if ns.check:
        status, variant, file_size, digest = inspect_target(spec, target_file)
        if status == "PATCHED" and variant is not None:
            print(f"[PATCHED] {spec['id']} ({variant['name']}): {target_file}")
            return 0
        if status == "ORIGINAL" and variant is not None:
            print(f"[ORIGINAL] {spec['id']} ({variant['name']}): {target_file} (patchable)")
            return 2
        print(
            f"[MISMATCH] {spec['id']}: {target_file} (size={file_size}, sha256={digest})",
            file=sys.stderr,
        )
        return 1

    try:
        if ns.revert:
            result = revert_patch(spec, target_file, dry_run=ns.dry_run)
            if result == "ALREADY_ORIGINAL":
                print(f"[ALREADY ORIGINAL] {spec['id']}: {target_file}")
            elif result == "DRY_RUN_REVERT":
                print(f"[DRY-RUN] would revert {spec['id']}: {target_file}")
            else:
                print(f"[REVERTED] {spec['id']}: {target_file}")
            return 0

        result = apply_patch(
            spec,
            target_file,
            dry_run=ns.dry_run,
            backup=not ns.no_backup,
            backup_ext=ns.backup_ext,
        )
        if result == "ALREADY_PATCHED":
            print(f"[ALREADY PATCHED] {spec['id']}: {target_file}")
        elif result == "DRY_RUN_PATCH":
            print(f"[DRY-RUN] would apply {spec['id']}: {target_file}")
        else:
            backup_note = (
                f" (backup: {target_file.name}{ns.backup_ext})"
                if not ns.no_backup
                else ""
            )
            print(f"[PATCHED] {spec['id']}: {target_file}{backup_note}")
        return 0
    except (OSError, ValueError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
