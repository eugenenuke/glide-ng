#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pure-stdlib Wise Installation System (GLBSSTUB) self-extractor unpacker."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from datetime import datetime
import os
from pathlib import Path
import re
import struct
import sys
import zlib

WISE_SCRIPT_SCAN_LIMIT = 512
WISE_PROBE_WINDOW = 262144
WISE_PREAMBLE_STREAM_LIMIT = 32
WISE_INSTALL_FILE_OPCODE = 0x00
WISE_INSTALL_FILE_HEADER_SIZE = 43
WISE_CRC_SIZE = 4
MAX_UNCOMPRESSED_SIZE = 512 * 1024 * 1024

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_NOT_WISE = 2

_INSTALL_FILE_RE = re.compile(rb"%([A-Za-z0-9_]+)%\\([^\x00-\x1f\x7f]+)\x00")


class WiseExtractError(Exception):
    """Raised when a Wise installer fails structural, CRC, or path checks."""


class NotWiseInstallerError(Exception):
    """Raised when the input file is not a recognized Wise self-extractor."""


@dataclass(frozen=True)
class WiseFileEntry:
    """Single Wise Install File opcode entry referencing a deflate payload."""

    root_var: str
    rel_path: str
    defl_start: int
    defl_end: int
    dos_date: int
    dos_time: int
    uncomp_size: int
    expected_crc: int


def find_exe_overlay_offset(data: bytes) -> int | None:
    """Return the first byte offset after all NE/PE segments and resources."""
    if len(data) < 0x40 or data[:2] != b"MZ":
        return None

    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    max_end = 0

    if e_lfanew + 0x34 <= len(data) and data[e_lfanew : e_lfanew + 2] == b"NE":
        seg_cnt = struct.unpack_from("<H", data, e_lfanew + 0x1C)[0]
        seg_off = e_lfanew + struct.unpack_from("<H", data, e_lfanew + 0x22)[0]
        res_off = e_lfanew + struct.unpack_from("<H", data, e_lfanew + 0x24)[0]
        align_shift = struct.unpack_from("<H", data, e_lfanew + 0x32)[0]
        align = 1 << align_shift

        for i in range(seg_cnt):
            entry_off = seg_off + i * 8
            if entry_off + 8 > len(data):
                break
            sector, length, _, _ = struct.unpack_from("<HHHH", data, entry_off)
            if sector:
                max_end = max(max_end, sector * align + (length or 65536))

        if res_off + 2 <= len(data):
            r_shift = struct.unpack_from("<H", data, res_off)[0]
            pos = res_off + 2
            while pos + 2 <= len(data):
                rtype = struct.unpack_from("<H", data, pos)[0]
                if rtype == 0 or pos + 8 > len(data):
                    break
                rcount = struct.unpack_from("<H", data, pos + 2)[0]
                pos += 8
                for _ in range(rcount):
                    if pos + 12 > len(data):
                        break
                    roff, rlen = struct.unpack_from("<HH", data, pos)
                    max_end = max(max_end, (roff << r_shift) + (rlen << r_shift))
                    pos += 12

    elif (
        e_lfanew + 24 <= len(data)
        and data[e_lfanew : e_lfanew + 4] == b"PE\x00\x00"
    ):
        num_sections = struct.unpack_from("<H", data, e_lfanew + 6)[0]
        opt_size = struct.unpack_from("<H", data, e_lfanew + 20)[0]
        sec_off = e_lfanew + 24 + opt_size
        for i in range(num_sections):
            entry_off = sec_off + i * 40
            if entry_off + 40 > len(data):
                break
            raw_size, raw_ptr = struct.unpack_from("<II", data, entry_off + 16)
            if raw_ptr and raw_size:
                max_end = max(max_end, raw_ptr + raw_size)

    return max_end if 0 < max_end < len(data) else None


def decompress_wise_stream(
    mv: memoryview, offset: int, probe_limit: int | None = None
) -> tuple[bytes, int] | None:
    """Decompress one CRC32-terminated raw-deflate Wise stream at offset."""
    if offset < 0 or offset >= len(mv):
        return None

    limit = probe_limit
    while True:
        end = min(len(mv), offset + limit) if limit is not None else len(mv)
        chunk = mv[offset:end]
        dec = zlib.decompressobj(-zlib.MAX_WBITS)
        try:
            out = dec.decompress(chunk)
        except zlib.error:
            return None

        if not dec.eof:
            if limit is not None and end < len(mv):
                limit = None
                continue
            return None

        comp_len = len(chunk) - len(dec.unused_data)
        if comp_len <= 0 or offset + comp_len + WISE_CRC_SIZE > len(mv):
            return None

        expected_crc = struct.unpack_from("<I", mv, offset + comp_len)[0]
        if (zlib.crc32(out) & 0xFFFFFFFF) != expected_crc:
            return None

        return (out, offset + comp_len + WISE_CRC_SIZE)


def parse_install_file_records(script: bytes) -> list[WiseFileEntry]:
    """Parse opcode 0x00 Install File entries out of the Wise script buffer."""
    entries: list[WiseFileEntry] = []
    for match in _INSTALL_FILE_RE.finditer(script):
        pos = match.start()
        if pos < WISE_INSTALL_FILE_HEADER_SIZE:
            continue

        op = script[pos - WISE_INSTALL_FILE_HEADER_SIZE]
        if op != WISE_INSTALL_FILE_OPCODE:
            continue

        defl_start, defl_end, dos_date, dos_time, uncomp_size = (
            struct.unpack_from("<IIHHI", script, pos - 40)
        )
        expected_crc = struct.unpack_from("<I", script, pos - WISE_CRC_SIZE)[0]
        if (
            defl_end <= defl_start
            or (defl_end - defl_start) < WISE_CRC_SIZE + 2
            or uncomp_size > MAX_UNCOMPRESSED_SIZE
        ):
            continue

        root_var = match.group(1).decode("ascii", errors="strict")
        rel_path = match.group(2).decode("cp437", errors="strict")
        entries.append(
            WiseFileEntry(
                root_var=root_var,
                rel_path=rel_path,
                defl_start=defl_start,
                defl_end=defl_end,
                dos_date=dos_date,
                dos_time=dos_time,
                uncomp_size=uncomp_size,
                expected_crc=expected_crc,
            )
        )
    return entries


def find_wise_script_and_stream_starts(
    data: bytes, overlay_start: int
) -> tuple[list[WiseFileEntry], list[int]]:
    """Locate the first Wise deflate stream, walk preamble streams, and parse script."""
    mv = memoryview(data)
    scan_end = min(len(data), overlay_start + WISE_SCRIPT_SCAN_LIMIT)

    first_offset: int | None = None
    first_result: tuple[bytes, int] | None = None
    for off in range(overlay_start, scan_end):
        res = decompress_wise_stream(mv, off, probe_limit=WISE_PROBE_WINDOW)
        if res is not None:
            first_offset = off
            first_result = res
            break

    if first_offset is None or first_result is None:
        raise NotWiseInstallerError("No Wise raw-deflate stream found after stub.")

    stream_starts: list[int] = [first_offset]
    parsed_entries: list[WiseFileEntry] = parse_install_file_records(first_result[0])

    cur = first_result[1]
    for _ in range(WISE_PREAMBLE_STREAM_LIMIT - 1):
        if cur >= len(data):
            break
        res = decompress_wise_stream(mv, cur)
        if res is None:
            break
        stream_starts.append(cur)
        if not parsed_entries:
            parsed_entries = parse_install_file_records(res[0])
        cur = res[1]

    if not parsed_entries:
        raise NotWiseInstallerError("No Wise Install File records found in script.")

    return parsed_entries, stream_starts


def find_data_base(
    data: bytes, stream_starts: list[int], entries: list[WiseFileEntry]
) -> int:
    """Resolve the file offset corresponding to script defl_start == 0."""
    mv = memoryview(data)
    probe = min(entries, key=lambda e: (e.defl_start != 0, e.defl_start))

    def verify_base(cand_base: int) -> bool:
        if cand_base < 0 or cand_base + probe.defl_end > len(data):
            return False
        tail_crc = struct.unpack_from(
            "<I", mv, cand_base + probe.defl_end - WISE_CRC_SIZE
        )[0]
        if tail_crc != probe.expected_crc:
            return False
        dec = zlib.decompressobj(-zlib.MAX_WBITS)
        try:
            out = dec.decompress(
                mv[
                    cand_base + probe.defl_start : cand_base
                    + probe.defl_end
                    - WISE_CRC_SIZE
                ]
            )
        except zlib.error:
            return False
        if not dec.eof or len(out) != probe.uncomp_size:
            return False
        return (zlib.crc32(out) & 0xFFFFFFFF) == probe.expected_crc

    for s_off in stream_starts:
        cand = s_off - probe.defl_start
        if verify_base(cand):
            return cand

    crc_bytes = struct.pack("<I", probe.expected_crc)
    search_pos = 0
    while True:
        hit = data.find(crc_bytes, search_pos)
        if hit < 0:
            break
        cand = hit + WISE_CRC_SIZE - probe.defl_end
        if verify_base(cand):
            return cand
        search_pos = hit + 1

    raise WiseExtractError(
        "Unable to locate valid Wise compressed payload data base offset."
    )


def resolve_safe_dest(
    dest_root: Path, root_var: str, rel_path: str, include_root_var: bool
) -> Path:
    """Sanitize a Wise archive path and verify it stays strictly within dest_root."""
    if "\x00" in root_var or "\x00" in rel_path:
        raise WiseExtractError(f"NUL byte in path: %{root_var}%\\{rel_path}")

    normalized = rel_path.replace("\\", "/")
    if normalized.startswith("/"):
        raise WiseExtractError(f"Absolute path not permitted: {rel_path}")

    rel_parts = normalized.split("/")
    if any(part in ("", ".", "..") or ":" in part for part in rel_parts):
        raise WiseExtractError(f"Unsafe archive path rejected: {rel_path}")

    if include_root_var:
        if (
            not root_var
            or root_var in (".", "..")
            or "/" in root_var
            or "\\" in root_var
            or ":" in root_var
        ):
            raise WiseExtractError(f"Unsafe root variable name: {root_var}")
        parts = [f"%{root_var}%", *rel_parts]
    else:
        parts = rel_parts

    dest_abs = dest_root.resolve()
    target_abs = dest_abs.joinpath(*parts).resolve()
    try:
        target_abs.relative_to(dest_abs)
    except ValueError as exc:
        raise WiseExtractError(
            f"Path traversal rejected outside destination: {rel_path}"
        ) from exc
    return target_abs


def _apply_dos_mtime(path: Path, dos_date: int, dos_time: int) -> None:
    if dos_date == 0:
        return
    try:
        year = 1980 + ((dos_date >> 9) & 0x7F)
        month = (dos_date >> 5) & 0x0F
        day = dos_date & 0x1F
        hour = (dos_time >> 11) & 0x1F
        minute = (dos_time >> 5) & 0x3F
        second = (dos_time & 0x1F) * 2
        ts = datetime(year, month, day, hour, minute, second).timestamp()
        os.utime(path, (ts, ts))
    except (ValueError, OSError, OverflowError):
        pass


def extract_wise_archive(
    archive: Path,
    dest: Path | None,
    *,
    root_var: str = "MAINDIR",
    extract_all: bool = False,
    list_only: bool = False,
    quiet: bool = False,
) -> list[WiseFileEntry]:
    """Inspect or extract files from a Wise self-extracting executable."""
    if not archive.is_file():
        raise WiseExtractError(f"Archive not found: {archive}")

    data = archive.read_bytes()
    overlay_start = find_exe_overlay_offset(data)
    if overlay_start is None:
        raise NotWiseInstallerError(
            f"No NE/PE overlay found in executable: {archive}"
        )

    entries, stream_starts = find_wise_script_and_stream_starts(
        data, overlay_start
    )

    if list_only:
        for entry in entries:
            print(
                f"%{entry.root_var}%\\{entry.rel_path}\t"
                f"{entry.uncomp_size}\t{entry.expected_crc:08x}"
            )
        return entries

    if dest is None:
        raise WiseExtractError("Destination directory is required for extraction.")

    selected = (
        entries
        if extract_all
        else [e for e in entries if e.root_var.upper() == root_var.upper()]
    )
    if not selected:
        scope = "any root" if extract_all else f"%{root_var}%"
        raise WiseExtractError(
            f"No Wise Install File entries matched {scope} in {archive}."
        )

    data_base = find_data_base(data, stream_starts, entries)
    mv = memoryview(data)
    dest.mkdir(parents=True, exist_ok=True)

    for entry in selected:
        target = resolve_safe_dest(
            dest, entry.root_var, entry.rel_path, include_root_var=extract_all
        )
        start = data_base + entry.defl_start
        end = data_base + entry.defl_end - WISE_CRC_SIZE
        if start < 0 or end > len(data) or start >= end:
            raise WiseExtractError(
                f"Corrupt payload span for {entry.rel_path} "
                f"({entry.defl_start}..{entry.defl_end})."
            )

        dec = zlib.decompressobj(-zlib.MAX_WBITS)
        try:
            payload = dec.decompress(mv[start:end])
        except zlib.error as exc:
            raise WiseExtractError(
                f"Deflate decompression failed for {entry.rel_path}: {exc}"
            ) from exc

        if not dec.eof or len(payload) != entry.uncomp_size:
            raise WiseExtractError(
                f"Uncompressed size mismatch for {entry.rel_path}: "
                f"got {len(payload)}, expected {entry.uncomp_size}."
            )

        actual_crc = zlib.crc32(payload) & 0xFFFFFFFF
        if actual_crc != entry.expected_crc:
            raise WiseExtractError(
                f"CRC32 mismatch for {entry.rel_path}: "
                f"got {actual_crc:08x}, expected {entry.expected_crc:08x}."
            )

        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(payload)
        _apply_dos_mtime(target, entry.dos_date, entry.dos_time)
        if not quiet:
            print(f"  {target}")

    return selected


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Extract files from 16/32-bit Wise Installation System (GLBSSTUB) "
            "self-extracting .exe patches without Wine."
        )
    )
    parser.add_argument("archive", type=Path, help="Path to Wise .exe archive")
    parser.add_argument(
        "dest",
        nargs="?",
        type=Path,
        help="Destination directory (optional when --list is used)",
    )
    parser.add_argument(
        "--root",
        default="MAINDIR",
        help="Wise variable root to extract directly (default: MAINDIR)",
    )
    parser.add_argument(
        "--all",
        action="store_true",
        dest="extract_all",
        help="Extract all Wise roots under %%VAR%%/ subpaths",
    )
    parser.add_argument(
        "-l",
        "--list",
        action="store_true",
        dest="list_only",
        help="List all Install File entries with size and CRC32",
    )
    parser.add_argument(
        "-q",
        "--quiet",
        action="store_true",
        help="Suppress per-file extraction output",
    )

    args = parser.parse_args(argv)
    if not args.list_only and args.dest is None:
        print(
            "Error: destination directory is required unless --list is used.",
            file=sys.stderr,
        )
        return EXIT_ERROR

    try:
        extract_wise_archive(
            args.archive,
            args.dest,
            root_var=args.root,
            extract_all=args.extract_all,
            list_only=args.list_only,
            quiet=args.quiet,
        )
    except NotWiseInstallerError as exc:
        if not args.quiet:
            print(f"Error: {exc}", file=sys.stderr)
        return EXIT_NOT_WISE
    except WiseExtractError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return EXIT_ERROR

    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
