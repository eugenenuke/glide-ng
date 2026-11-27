#!/usr/bin/env python3
"""Headless stdlib-only unit tests for scripts/dos_diag.py (DosDiagToolTests)."""

from __future__ import annotations

import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib


REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT_PATH = REPO_ROOT / "scripts" / "dos_diag.py"
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import dos_diag  # noqa: E402


def _make_mz16_payload(code: bytes) -> bytes:
    """Wrap raw 16-bit code in a 64-byte MZ header (4 paragraphs) with bogus e_lfanew like WarpWrap."""
    hdr_bytes = 64
    total = hdr_bytes + len(code)
    pages = (total + 511) // 512
    last_page = total % 512
    mz = bytearray(hdr_bytes)
    struct.pack_into("<2sHHHH", mz, 0, b"MZ", last_page, pages, 0, hdr_bytes // 16)
    struct.pack_into("<I", mz, 0x3C, 0xD3000003)
    return bytes(mz) + code


def _make_le_dos4gw(obj1_code: bytes, obj2_data: bytes) -> bytes:
    """Synthesize a minimal MZ + 2-object DOS/32 LE binary with DOS/4GW markers."""
    mz_size = 0x80
    le_off = mz_size
    page_size = 0x1000
    obj_tbl_rel = 0xC4
    obj_tbl_off = le_off + obj_tbl_rel
    data_pages_off = 0x1000

    # Pad up to data_pages_off + 2 pages so page map spans both objects cleanly.
    buf = bytearray(data_pages_off + page_size * 2)
    struct.pack_into("<2sHHHH", buf, 0, b"MZ", 0, 1, 0, 4)
    struct.pack_into("<I", buf, 0x3C, le_off)

    buf[le_off : le_off + 4] = b"LE\x00\x00"
    struct.pack_into("<I", buf, le_off + 0x28, page_size)
    struct.pack_into("<I", buf, le_off + 0x40, obj_tbl_rel)
    struct.pack_into("<I", buf, le_off + 0x44, 2)
    struct.pack_into("<I", buf, le_off + 0x80, data_pages_off)

    # Object 1: code at base 0x10000, page 1..1
    struct.pack_into("<IIIIII", buf, obj_tbl_off, len(obj1_code), 0x10000, 0x2045, 1, 1, 0)
    # Object 2: data at base 0x20000, page 2..2
    struct.pack_into("<IIIIII", buf, obj_tbl_off + 24, len(obj2_data), 0x20000, 0x2043, 2, 1, 0)

    buf[data_pages_off : data_pages_off + len(obj1_code)] = obj1_code
    buf[data_pages_off + page_size : data_pages_off + page_size + len(obj2_data)] = obj2_data
    return bytes(buf)


def _make_pe32_glide(code: bytes, dll_name: bytes = b"glide2x.dll") -> bytes:
    """Synthesize a minimal Win32 PE32 binary importing dll_name with a .text + .idata section."""
    pe_off = 0x80
    opt_size = 0xE0
    sec_off = pe_off + 24 + opt_size
    text_raw = 0x400
    idata_raw = 0x600
    total = 0x800
    buf = bytearray(total)

    buf[0:2] = b"MZ"
    struct.pack_into("<I", buf, 0x3C, pe_off)
    buf[pe_off : pe_off + 4] = b"PE\x00\x00"
    struct.pack_into("<HHIIIHH", buf, pe_off + 4, 0x14C, 2, 0, 0, 0, opt_size, 0x0102)
    opt_off = pe_off + 24
    struct.pack_into("<H", buf, opt_off, 0x10B)
    struct.pack_into("<I", buf, opt_off + 28, 0x400000)
    # Import Directory RVA = 0x2000, size = 40
    struct.pack_into("<II", buf, opt_off + 96 + 8, 0x2000, 40)

    # Section 1: .text (RVA 0x1000, raw 0x400)
    struct.pack_into(
        "<8sIIIIIIHHI", buf, sec_off, b".text\x00\x00\x00", max(16, len(code)), 0x1000, 0x200, text_raw, 0, 0, 0, 0, 0x60000020
    )
    # Section 2: .idata (RVA 0x2000, raw 0x600)
    struct.pack_into(
        "<8sIIIIIIHHI", buf, sec_off + 40, b".idata\x00\x00", 0x100, 0x2000, 0x200, idata_raw, 0, 0, 0, 0, 0xC0000040
    )
    buf[text_raw : text_raw + len(code)] = code
    # Import descriptor 0: Name RVA = 0x2040, FirstThunk = 0x2080
    struct.pack_into("<IIIII", buf, idata_raw, 0x2080, 0, 0, 0x2040, 0x2080)
    buf[idata_raw + 0x40 : idata_raw + 0x40 + len(dll_name) + 1] = dll_name + b"\x00"
    return bytes(buf)


def _iso_both_endian_u32(buf: bytearray, off: int, val: int) -> None:
    struct.pack_into("<II", buf, off, val, struct.unpack(">I", struct.pack("<I", val))[0])


def _iso_both_endian_u16(buf: bytearray, off: int, val: int) -> None:
    struct.pack_into("<HH", buf, off, val, struct.unpack(">H", struct.pack("<H", val))[0])


def _iso_dir_rec(name_bytes: bytes, lba: int, size: int, is_dir: bool) -> bytes:
    flags = 0x02 if is_dir else 0x00
    rec_len = 33 + len(name_bytes)
    if rec_len % 2 == 1:
        rec_len += 1
    rec = bytearray(rec_len)
    rec[0] = rec_len
    _iso_both_endian_u32(rec, 2, lba)
    _iso_both_endian_u32(rec, 10, size)
    rec[18:25] = bytes([97, 7, 15, 12, 30, 0, 0])  # 1997-07-15 12:30:00
    rec[25] = flags
    _iso_both_endian_u16(rec, 28, 1)
    rec[32] = len(name_bytes)
    rec[33 : 33 + len(name_bytes)] = name_bytes
    return bytes(rec)


def _build_synthetic_iso() -> Tuple[bytes, Dict[str, bytes]]:
    """Build a valid 2048-byte/sector ISO-9660 image with nested dirs and files."""
    files = {
        "README.TXT": b"JetFighter / Extreme Assault Synthetic README\r\nMEMSIZE=32\r\n",
        "AD/INSTALL.BAT": b"@cd ad\r\n@setup\r\n",
        "AD/SFX/DRV/SETSOUND.EXE": b"MZ_FAKE_SETSOUND_PAYLOAD_" + b"X" * 128,
    }
    # Layout (LBAs):
    # 0..15: system area
    # 16: PVD
    # 17: VDT (0xFF)
    # 18: root dir
    # 19: AD dir
    # 20: AD/SFX dir
    # 21: AD/SFX/DRV dir
    # 22: README.TXT
    # 23: AD/INSTALL.BAT
    # 24: AD/SFX/DRV/SETSOUND.EXE
    sectors = [bytearray(2048) for _ in range(25)]

    def pack_dir(lba: int, recs: Sequence[bytes]) -> int:
        sec = sectors[lba]
        pos = 0
        for r in recs:
            sec[pos : pos + len(r)] = r
            pos += len(r)
        return pos

    # Build subdirectories first to know sizes
    drv_sz = pack_dir(
        21,
        [
            _iso_dir_rec(b"\x00", 21, 2048, True),
            _iso_dir_rec(b"\x01", 20, 2048, True),
            _iso_dir_rec(b"SETSOUND.EXE;1", 24, len(files["AD/SFX/DRV/SETSOUND.EXE"]), False),
        ],
    )
    sfx_sz = pack_dir(
        20,
        [
            _iso_dir_rec(b"\x00", 20, 2048, True),
            _iso_dir_rec(b"\x01", 19, 2048, True),
            _iso_dir_rec(b"DRV", 21, 2048, True),
        ],
    )
    ad_sz = pack_dir(
        19,
        [
            _iso_dir_rec(b"\x00", 19, 2048, True),
            _iso_dir_rec(b"\x01", 18, 2048, True),
            _iso_dir_rec(b"INSTALL.BAT;1", 23, len(files["AD/INSTALL.BAT"]), False),
            _iso_dir_rec(b"SFX", 20, 2048, True),
        ],
    )
    root_sz = pack_dir(
        18,
        [
            _iso_dir_rec(b"\x00", 18, 2048, True),
            _iso_dir_rec(b"\x01", 18, 2048, True),
            _iso_dir_rec(b"README.TXT;1", 22, len(files["README.TXT"]), False),
            _iso_dir_rec(b"AD", 19, 2048, True),
        ],
    )
    _ = (drv_sz, sfx_sz, ad_sz, root_sz)

    # PVD at LBA 16
    pvd = sectors[16]
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[40:72] = b"GLIDE_TEST".ljust(32, b" ")
    _iso_both_endian_u32(pvd, 80, len(sectors))
    _iso_both_endian_u16(pvd, 120, 1)
    _iso_both_endian_u16(pvd, 124, 1)
    _iso_both_endian_u16(pvd, 128, 2048)
    root_rec = _iso_dir_rec(b"\x00", 18, 2048, True)
    pvd[156 : 156 + len(root_rec)] = root_rec

    # Terminator at LBA 17
    sectors[17][0] = 255
    sectors[17][1:6] = b"CD001"
    sectors[17][6] = 1

    # File extents
    for lba, rel in ((22, "README.TXT"), (23, "AD/INSTALL.BAT"), (24, "AD/SFX/DRV/SETSOUND.EXE")):
        payload = files[rel]
        sectors[lba][: len(payload)] = payload

    return b"".join(sectors), files


def _png_chunk(ctype: bytes, cdata: bytes) -> bytes:
    crc = zlib.crc32(ctype + cdata) & 0xFFFFFFFF
    return struct.pack(">I4s", len(cdata), ctype) + cdata + struct.pack(">I", crc)


def _encode_rgb_png(w: int, h: int, rgb: bytes, row_filters: Sequence[int] = (0,)) -> bytes:
    """Encode a non-interlaced 8-bit RGB PNG using specified per-row filter type(s)."""
    stride = w * 3
    raw = bytearray()
    prev = bytes(stride)
    for y in range(h):
        ftype = row_filters[y % len(row_filters)]
        row = rgb[y * stride : (y + 1) * stride]
        raw.append(ftype)
        if ftype == 0:
            raw.extend(row)
        elif ftype == 1:
            for x in range(stride):
                a = row[x - 3] if x >= 3 else 0
                raw.append((row[x] - a) & 0xFF)
        elif ftype == 2:
            for x in range(stride):
                raw.append((row[x] - prev[x]) & 0xFF)
        elif ftype == 3:
            for x in range(stride):
                a = row[x - 3] if x >= 3 else 0
                raw.append((row[x] - ((a + prev[x]) >> 1)) & 0xFF)
        elif ftype == 4:
            for x in range(stride):
                a = row[x - 3] if x >= 3 else 0
                b = prev[x]
                c = prev[x - 3] if x >= 3 else 0
                raw.append((row[x] - dos_diag._paeth(a, b, c)) & 0xFF)
        prev = row

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(bytes(raw)))
        + _png_chunk(b"IEND", b"")
    )


def _encode_indexed_png(w: int, h: int, indices: bytes, palette_rgb: bytes) -> bytes:
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(indices[y * w : (y + 1) * w])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"PLTE", palette_rgb)
        + _png_chunk(b"IDAT", zlib.compress(bytes(raw)))
        + _png_chunk(b"IEND", b"")
    )


class DosDiagTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp(prefix="test_dos_diag_"))

    def tearDown(self) -> None:
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _run_cli(self, *cli_args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(SCRIPT_PATH)] + list(cli_args),
            capture_output=True,
            text=True,
            check=False,
        )

    def test_exe_info_and_strings(self) -> None:
        # Obj 1 machine code: mov eax,0x10020; call $+5 (relative); out al,$0x43; ret
        # 0x10000: b0 36 (mov $0x36, %al)
        # 0x10002: e6 43 (out %al, $0x43)
        # 0x10004: e8 05 00 00 00 (call 0x1000e)
        # 0x10009: b4 4b cd 21 c3 (mov $0x4b,%ah; int $0x21; ret)
        # 0x1000e: 90 c3 (nop; ret)
        code = bytes.fromhex("b036e643e805000000b44bcd21c390c3")
        data_obj = b"DOS/4GW\x00GLIDE2X.OVL\x00grSstWinOpen\x00"
        le_path = self.tmp / "GAME_D4G.EXE"
        le_path.write_bytes(_make_le_dos4gw(code, data_obj))

        cw_payload = _make_mz16_payload(b"\xb8\x00\x4c\xcd\x21" + b"WARPWRAP1\x00CauseWay\x00sst1Init\x00")
        cw_path = self.tmp / "SETSND.EXE"
        cw_path.write_bytes(cw_payload)
        cw_copy = self.tmp / "SETSND_COPY.EXE"
        cw_copy.write_bytes(cw_payload)

        pe_path = self.tmp / "GAME_WIN.EXE"
        pe_path.write_bytes(_make_pe32_glide(b"\xc3" * 8, b"glide2x.dll"))

        res = self._run_cli("exe-info", "--compare", "--entropy", "--json", str(le_path), str(cw_path), str(cw_copy), str(pe_path))
        self.assertEqual(res.returncode, 0, res.stderr)
        payload = json.loads(res.stdout)
        self.assertEqual(len(payload["files"]), 4)

        f_le, f_cw, _f_copy, f_pe = payload["files"]
        self.assertEqual(f_le["format"], "DOS/32 LE")
        self.assertIn("DOS/4GW", f_le["extenders"])
        self.assertIn("GLIDE2X.OVL", f_le["dynamic_ovls"])
        self.assertEqual(len(f_le["objects"]), 2)
        self.assertGreater(f_le["entropy_avg"], 0.0)

        self.assertEqual(f_cw["format"], "MZ16")
        self.assertIn("WarpWrap", f_cw["extenders"])
        self.assertIn("CauseWay", f_cw["extenders"])
        self.assertIn("sst1Init", f_cw["static_sst_markers"])

        self.assertEqual(f_pe["format"], "Win32 PE32")
        self.assertIn("glide2x.dll", f_pe["glide_dlls"])
        self.assertEqual(payload["byte_identical_groups"], [["SETSND.EXE", "SETSND_COPY.EXE"]])

        # exe-strings with VMA resolution into Obj 2 (base 0x20000)
        sres = self._run_cli("exe-strings", str(le_path), "--preset", "glide", "--json")
        self.assertEqual(sres.returncode, 0, sres.stderr)
        spay = json.loads(sres.stdout)
        texts = [m["text"] for m in spay["matches"]]
        self.assertTrue(any("GLIDE2X.OVL" in t for t in texts))
        self.assertTrue(all(m["vma"] is not None and m["vma"] >= 0x20000 for m in spay["matches"]))

    def test_exe_disasm(self) -> None:
        if not shutil.which("objdump"):
            self.skipTest("objdump not installed")
        code = bytes.fromhex("b036e643e805000000b44bcd21c390c3")
        le_path = self.tmp / "DISASM.EXE"
        le_path.write_bytes(_make_le_dos4gw(code, b"DOS/4GW\x00"))
        raw_out = self.tmp / "disasm.txt"

        res = self._run_cli("exe-disasm", str(le_path), "--preset", "timer", "--context", "1", "--raw-out", str(raw_out))
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("10002:", res.stdout)
        self.assertTrue(raw_out.is_file())

        cres = self._run_cli("exe-disasm", str(le_path), "--callers", "0x1000e", "--range", "0x10000:0x10010")
        self.assertEqual(cres.returncode, 0, cres.stderr)
        self.assertIn("10004:", cres.stdout)

    def test_disc_iso_cue_and_mdf(self) -> None:
        iso_bytes, expected_files = _build_synthetic_iso()
        n_sec = len(iso_bytes) // 2048

        iso_p = self.tmp / "test.iso"
        iso_p.write_bytes(iso_bytes)

        # Build Mode1/2352 .bin + .cue (Data + 2 Audio tracks)
        bin_p = self.tmp / "TEST_GAME.BIN"
        bin_buf = bytearray()
        for lba in range(n_sec):
            sec = iso_bytes[lba * 2048 : (lba + 1) * 2048]
            bin_buf.extend(b"\x00\xff\xff\xff" + b"\x00" * 12)  # 16-byte sync/hdr
            bin_buf.extend(sec)
            bin_buf.extend(b"\x00" * 288)  # 288-byte ECC/EDC -> 2352
        bin_buf.extend(b"\x00" * (2352 * 4))
        bin_p.write_bytes(bytes(bin_buf))

        cue_p = self.tmp / "Test_Game.cue"
        # Intentionally differ filename case from TEST_GAME.BIN to test case-insensitive CUE matching.
        cue_p.write_text(
            'FILE "Test_Game.bin" BINARY\r\n'
            "  TRACK 01 MODE1/2352\r\n"
            "    INDEX 01 00:00:00\r\n"
            "  TRACK 02 AUDIO\r\n"
            "    INDEX 01 00:00:25\r\n"
            "  TRACK 03 AUDIO\r\n"
            "    INDEX 01 00:00:27\r\n",
            encoding="utf-8",
        )

        # Build Mode1/2448 .mdf + .mds
        mdf_p = self.tmp / "Mdf_Game.mdf"
        mds_p = self.tmp / "Mdf_Game.mds"
        mdf_buf = bytearray()
        for lba in range(n_sec):
            sec = iso_bytes[lba * 2048 : (lba + 1) * 2048]
            mdf_buf.extend(b"\x00\xff\xff\xff" + b"\x00" * 12 + sec + b"\x00" * (288 + 96))
        mdf_p.write_bytes(bytes(mdf_buf))
        mds_p.write_bytes(b"MEDIA DESCRIPTOR")

        for label, img, stride, doff in (
            ("iso", iso_p, 2048, 0),
            ("cue", cue_p, 2352, 16),
            ("mds", mds_p, 2448, 16),
        ):
            ires = self._run_cli("disc", "info", str(img), "--json")
            self.assertEqual(ires.returncode, 0, ires.stderr)
            ipay = json.loads(ires.stdout)
            self.assertEqual(ipay["sector_stride"], stride)
            self.assertEqual(ipay["data_offset"], doff)
            self.assertEqual(ipay["volume_id"], "GLIDE_TEST")
            if label == "cue":
                self.assertEqual(len(ipay["tracks"]), 3)

            lres = self._run_cli("disc", "ls", str(img), "--recursive", "--glob", "*.exe", "--json")
            self.assertEqual(lres.returncode, 0, lres.stderr)
            lpay = json.loads(lres.stdout)
            self.assertEqual([e["path"] for e in lpay["entries"]], ["AD/SFX/DRV/SETSOUND.EXE"])

            cres = self._run_cli("disc", "cat", str(img), "ad\\install.bat")
            self.assertEqual(cres.returncode, 0, cres.stderr)
            self.assertIn("@setup", cres.stdout)

            out_dir = self.tmp / f"out_{label}"
            xres = self._run_cli("disc", "extract", str(img), "AD", "--out", str(out_dir))
            self.assertEqual(xres.returncode, 0, xres.stderr)
            self.assertEqual(
                (out_dir / "AD" / "SFX" / "DRV" / "SETSOUND.EXE").read_bytes(),
                expected_files["AD/SFX/DRV/SETSOUND.EXE"],
            )

    def test_img_analyze_png_ppm_bbox_and_diff(self) -> None:
        # 1) 80x60 RGB image: black except bottom-left 40x30 quarter (x=0..39, y=30..59)
        w, h = 80, 60
        rgb = bytearray(w * h * 3)
        for y in range(30, 60):
            for x in range(0, 40):
                off = (y * w + x) * 3
                rgb[off : off + 3] = bytes((200, 10, 200))  # magenta
        png_filtered = self.tmp / "bl_quarter.png"
        png_filtered.write_bytes(_encode_rgb_png(w, h, bytes(rgb), row_filters=(0, 1, 2, 3, 4)))

        # Modified PNG for --diff
        rgb2 = bytearray(rgb)
        rgb2[0:3] = bytes((0, 0, 255))  # top-left blue pixel
        png_mod = self.tmp / "mod.png"
        png_mod.write_bytes(_encode_rgb_png(w, h, bytes(rgb2), row_filters=(4,)))

        res = self._run_cli(
            "img-analyze",
            str(png_filtered),
            str(png_mod),
            "--diff",
            "--bucket",
            "custom_pink=190-210,5-15,190-210",
            "--json",
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        pay = json.loads(res.stdout)
        img0 = pay["images"][0]
        self.assertEqual(img0["bbox"], [0, 30, 39, 59])
        self.assertEqual(img0["bbox_w"], 40)
        self.assertEqual(img0["bbox_h"], 30)
        self.assertEqual(img0["bbox_coverage_pct"], 25.0)
        self.assertEqual(img0["buckets"]["magenta"], 1200)
        self.assertEqual(img0["buckets"]["custom_pink"], 1200)
        self.assertEqual(pay["diffs"][0]["changed_pixels"], 1)

        # 2) Indexed PNG + P6 PPM with comments
        pal_png = self.tmp / "pal.png"
        pal = bytes([0, 0, 220, 170, 170, 170])  # idx 0=blue, idx 1=gray
        pal_png.write_bytes(_encode_indexed_png(4, 2, bytes([0, 0, 1, 1, 0, 1, 0, 1]), pal))

        ppm_p = self.tmp / "test.ppm"
        ppm_p.write_bytes(b"P6\n# header comment\n2 2\n255\n" + bytes([0, 0, 0] * 4))

        pres = self._run_cli("img-analyze", str(pal_png), str(ppm_p), "--json")
        self.assertEqual(pres.returncode, 0, pres.stderr)
        ppay = json.loads(pres.stdout)
        self.assertEqual(ppay["images"][0]["buckets"]["blue"], 4)
        self.assertEqual(ppay["images"][0]["buckets"]["gray"], 4)
        self.assertTrue(ppay["images"][1]["all_black"])

    def test_dosbox_run_and_probe_helpers(self) -> None:
        # 1) parse_step DSL
        self.assertEqual(dos_diag.parse_step("wait:2.5"), {"action": "wait", "seconds": 2.5})
        self.assertEqual(dos_diag.parse_step("wait-file:DIG.INI:12"), {"action": "wait-file", "path": "DIG.INI", "timeout": 12.0})
        self.assertEqual(dos_diag.parse_step("keys:Return,Down,Return:0.4"), {"action": "keys", "keys": ["Return", "Down", "Return"], "delay": 0.4})
        self.assertEqual(dos_diag.parse_step("type:C:\\TEST"), {"action": "type", "text": "C:\\TEST"})
        self.assertEqual(dos_diag.parse_step("click:100,200:2"), {"action": "click", "x": 100, "y": 200, "btn": 2})
        self.assertEqual(dos_diag.parse_step("shot:/tmp/out.png"), {"action": "shot", "out": "/tmp/out.png"})
        with self.assertRaises(ValueError):
            dos_diag.parse_step("bogus:123")

        # 2) normalize_dos_command & build_dosbox_conf
        self.assertEqual(dos_diag.normalize_dos_command("SETSOUND.BAT"), "call SETSOUND.BAT")
        self.assertEqual(dos_diag.normalize_dos_command("@INSTALL.BAT /q"), "@call INSTALL.BAT /q")
        self.assertEqual(dos_diag.normalize_dos_command("call SETSOUND.BAT"), "call SETSOUND.BAT")
        self.assertEqual(dos_diag.normalize_dos_command("INSTALL"), "call INSTALL")
        self.assertEqual(dos_diag.normalize_dos_command("D:\\SETUP"), "call D:\\SETUP")
        self.assertEqual(dos_diag.normalize_dos_command("GAME.EXE -hires"), "GAME.EXE -hires")
        for keep in (
            "cd GAME",
            "cd..",
            "cd\\",
            "cd/foo",
            "set DOS16M=:8192",
            "cycles fixed 75000",
            "d:",
            "xcopy /y P:\\*.* GAME\\",
        ):
            self.assertEqual(dos_diag.normalize_dos_command(keep), keep)

        many_cmds = [f"P{i}.EXE" for i in range(1, 15)]
        conf_txt = dos_diag.build_dosbox_conf(
            "dbx",
            memsize=63,
            cycles="75000",
            glide=True,
            overrides=["cpu.use dynamic core with fpu=true"],
            autoexec_lines=many_cmds,
        )
        self.assertIn("memsize = 63", conf_txt)
        self.assertIn("[voodoo]\nglide = true", conf_txt)
        self.assertIn("use dynamic core with fpu = true", conf_txt)
        self.assertIn("[autoexec]\nP1.EXE", conf_txt)
        self.assertIn("P14.EXE", conf_txt)

        # 3) dosbox-run --dry-run (sandbox + --dos-env + Wayland stripped + [autoexec])
        src_game = self.tmp / "src_game"
        src_game.mkdir()
        (src_game / "KEEP.EXE").write_bytes(b"MZ")
        (src_game / "SKIP.DAT").write_bytes(b"BIG")
        steps_f = self.tmp / "steps.txt"
        steps_f.write_text("# comment\nwait:1.0\n", encoding="utf-8")
        res = self._run_cli(
            "dosbox-run",
            "--emu",
            "dbx",
            "--sandbox-copy",
            str(src_game),
            "--sandbox-include",
            "KEEP.EXE",
            "--dos-env",
            "DOS16M=:8192",
            "--cmd",
            "KEEP.EXE",
            "--cmd",
            "TEST.BAT",
            "--exit",
            "--steps-file",
            str(steps_f),
            "--dry-run",
            "--json",
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        dpay = json.loads(res.stdout)
        self.assertTrue(dpay["wayland_stripped"])
        self.assertEqual(dpay["display_mode"], "dummy")
        self.assertNotIn("-c", dpay["cmd"])
        self.assertIn("set DOS16M=:8192", dpay["autoexec"])
        self.assertIn("KEEP.EXE", dpay["autoexec"])
        self.assertIn("call TEST.BAT", dpay["autoexec"])
        self.assertIn("exit", dpay["autoexec"])
        self.assertIn("[autoexec]", dpay["conf"])
        self.assertIn("call TEST.BAT", dpay["conf"])

        # 4) PROBE_COM_HEX & parse_probe_bin
        probe_bytes = bytes.fromhex(dos_diag.PROBE_COM_HEX)
        self.assertEqual(len(probe_bytes), 162)
        self.assertEqual(probe_bytes.index(b"PROBE.BIN\x00"), 0x80)
        fake_bin = struct.pack("<HBBHHHHHIIH", 0x0202, 0xF8, 0xEC, 0xFEA5, 0xF000, 0x1280, 0xF000, 0x1687, 100, 114, 0)
        parsed = dos_diag.parse_probe_bin(fake_bin)
        self.assertTrue(parsed["if_enabled"])
        self.assertFalse(parsed["irq0_masked"])
        self.assertEqual(parsed["ivt_08h"], "f000:fea5")
        self.assertEqual(parsed["ticks_delta"], 14)

        # 5) load_launcher_conf
        lconf = self.tmp / "launcher.conf"
        lconf.write_text('# comment\nDOSBOX_SVN="$HOME/bin/dosbox"\nDOSBOX_X="/usr/bin/dosbox-x" # inline\n', encoding="utf-8")
        loaded = dos_diag.load_launcher_conf(lconf)
        self.assertEqual(loaded["DOSBOX_SVN"], os.path.join(os.path.expanduser("~"), "bin/dosbox"))
        self.assertEqual(loaded["DOSBOX_X"], "/usr/bin/dosbox-x")

    def test_no_pii_in_script_or_test(self) -> None:
        pii_re = re.compile(r"/" + r"home/|/" + r"Users/|C:\\\\Users\\\\|\.tar\.zst")
        for fpath in (SCRIPT_PATH, Path(__file__)):
            txt = fpath.read_text(encoding="utf-8")
            m = pii_re.search(txt)
            self.assertIsNone(m, f"Found forbidden path/PII pattern in {fpath}: {m}")


if __name__ == "__main__":
    unittest.main()
