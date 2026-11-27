#!/usr/bin/env python3
"""DOSBox, DOS/32 binary, optical disc, and screenshot triage helper.

Pure Python 3.8+ standard library (zero third-party pip dependencies). Invokes
optional system CLI tools (`objdump`, `Xvfb`, `xdotool`, `ffmpeg`/`import`,
`dosbox`, `dosbox-x`, `dosbox-staging`) only for subcommands that need them.

Subcommands:
  exe-info      Inspect MZ16 / DOS/32 LE/LX / Win32 PE binaries & compare builds
  exe-strings   Extract filtered/preset ASCII strings with file & VMA offsets
  exe-disasm    Targeted objdump disassembly for LE/LX objects, PE sections, MZ16
  disc          Read-only ISO-9660 / CUE+BIN / MDF+MDS inspector & extractor
  img-analyze   Pure-stdlib PNG/PPM screenshot validator, bbox & color buckets
  dosbox-run    Wayland-safe headless DOSBox runner (dummy/Xvfb) + input/shots
  dosbox-probe  Fast dummy-display DOS MEM / env / interrupt / PIT runtime probe
"""

from __future__ import annotations

import argparse
from collections import Counter
import fnmatch
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, Iterable, List, Optional, Sequence, Tuple
import zlib


# ---------------------------------------------------------------------------
# Constants & Presets
# ---------------------------------------------------------------------------

# 162-byte 16-bit DOS .COM probe:
#   Records FLAGS (IF), master/slave PIC IMR (0x21/0xA1), IVT 08h/1Ch vectors,
#   INT 2Fh AX=1687h DPMI presence, and BIOS tick counter 0040:006Ch before/after
#   a tight 64x65536 loop, then writes 24 bytes to "PROBE.BIN" in CWD and exits.
PROBE_COM_HEX = (
    "9c58a38a01e421a28c01e4a1a28d0131c08ec026a12000a38e0126a12200a390"
    "0126a17000a3920126a17200a39401b88716cd2fa39601b840008ec026a16c00"
    "a3980126a16e00a39a01b9400031d24a75fde2f926a16c00a39c0126a16e00a3"
    "9e01b43c31c9ba8001cd2189c3b440b91800ba8a01cd21b43ecd21b8004ccd21"
    "50524f42452e42494e00"
    + "00" * 24
)

EXTENDER_SIGNATURES: Sequence[Tuple[bytes, str]] = (
    (b"DOS/4GW", "DOS/4GW"),
    (b"DOS/4G", "DOS/4G"),
    (b"WARPWRAP1", "WarpWrap"),
    (b"CauseWay", "CauseWay"),
    (b"DOS/32A", "DOS/32A"),
    (b"PMODE/W", "PMODE/W"),
    (b"CWSDPMI", "DJGPP/CWSDPMI"),
    (b"Phar Lap", "Phar Lap"),
    (b"PKLITE", "PKLITE"),
    (b"LZ91", "LZEXE 0.91"),
    (b"UPX!", "UPX"),
)

DYNAMIC_OVL_MARKERS = (b"glide2x.ovl", b"glide.ovl")
STATIC_SST_MARKERS = (
    b"sst1Init",
    b"sst1InitMapBoard",
    b"pciMapPhysicalToLinear",
    b"fxpci",
)
GLIDE_DLL_RE = re.compile(
    r"^(glide(2x|3x)?|3dfxgl|sst1init|fxmemmap)\.dll$", re.IGNORECASE
)

STRING_PRESETS: Dict[str, str] = {
    "glide": r"grSst|grGlide|GLIDE2X\.OVL|GLIDE\.OVL|sst1Init|FX_GLIDE|SST_|Voodoo|3Dfx",
    "dos-exec": r"EXECUTE_|COMSPEC|DOS4G|DOS16M|CauseWay|SETSOUND|INSTALL\.SCR|\.EXE|\.BAT|\.OVL",
    "audio": r"BLASTER|SB16|Sound Blaster|Miles|AIL_|MSS|DIG\.INI|MDI\.INI|IRQ|DMA",
    "video": r"VESA|640x480|800x600|320x200|VGA|LFB",
    "memory": r"memsize|XMS|EMS|DPMI|VCPI|DOS16M|not enough.*mem|Meg|RAM",
}

DISASM_PRESETS: Dict[str, str] = {
    "timer": r"out.*0x4[03]|in.*0x40|\$0x36,|int\s+\$0x(8|1c)\b",
    "interrupts": r"int\s+\$0x(21|31|33|10|8|9|1c)\b|mov\s+\$0x(25|35),%ah",
    "exec": r"mov\s+\$0x4b,%ah|\$0x4b00,",
    "ports": r"\b(in|out)[bwl]?\s",
    "pci": r"0xcf[8c]",
}

# Candidate sector layouts (sector_stride, user_data_offset) checked against PVD at LBA 16.
ISO_SECTOR_LAYOUTS: Sequence[Tuple[int, int]] = (
    (2048, 0),
    (2352, 16),
    (2352, 24),
    (2448, 16),
    (2448, 24),
    (2336, 8),
)

COLOR_BUCKETS: Dict[str, Tuple[int, int, int, int, int, int]] = {
    "black": (0, 8, 0, 8, 0, 8),
    "white": (235, 255, 235, 255, 235, 255),
    "gray": (141, 199, 141, 199, 141, 199),
    "blue": (0, 39, 0, 39, 121, 255),
    "magenta": (121, 255, 0, 39, 121, 255),
    "red": (121, 255, 0, 39, 0, 39),
    "green": (0, 39, 121, 255, 0, 39),
    "cyan": (0, 39, 121, 255, 121, 255),
    "yellow": (121, 255, 121, 255, 0, 39),
}


# ---------------------------------------------------------------------------
# Shared Utilities & Emulator Discovery
# ---------------------------------------------------------------------------

def _expand_conf_value(val: str) -> str:
    home = os.path.expanduser("~")
    xdg_conf = os.environ.get("XDG_CONFIG_HOME") or os.path.join(home, ".config")
    val = val.replace("${HOME}", home).replace("$HOME", home)
    val = val.replace("${XDG_CONFIG_HOME}", xdg_conf).replace("$XDG_CONFIG_HOME", xdg_conf)
    if val == "~" or val.startswith("~/"):
        val = os.path.join(home, val[2:]) if len(val) > 1 else home
    return val


def load_launcher_conf(conf_path: Optional[Path] = None) -> Dict[str, str]:
    """Load simple KEY=VALUE pairs from glide-ng/dosbox-launcher.conf if present."""
    if conf_path is None:
        env_conf = os.environ.get("GLIDE_DOSBOX_CONF")
        if env_conf:
            conf_path = Path(env_conf)
        else:
            xdg = os.environ.get("XDG_CONFIG_HOME") or os.path.join(
                os.path.expanduser("~"), ".config"
            )
            conf_path = Path(xdg) / "glide-ng" / "dosbox-launcher.conf"
    result: Dict[str, str] = {}
    if not conf_path.is_file():
        return result
    for raw in conf_path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, val = line.split("=", 1)
        key = key.strip()
        if not re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", key):
            continue
        val = val.strip()
        if val and val[0] in ("'", '"'):
            end_q = val.find(val[0], 1)
            if end_q != -1:
                val = val[1:end_q]
        else:
            val = val.split("#", 1)[0].strip()
        result[key] = _expand_conf_value(val)
    return result


def discover_dosbox(
    emu: str,
    explicit_bin: Optional[str] = None,
    conf: Optional[Dict[str, str]] = None,
) -> Optional[str]:
    """Locate the target DOSBox executable from CLI flag, launcher conf, or PATH."""
    if explicit_bin:
        p = Path(explicit_bin)
        if p.is_file() and os.access(str(p), os.X_OK):
            return str(p)
        found = shutil.which(explicit_bin)
        return found

    if conf is None:
        conf = load_launcher_conf()
    key_map = {
        "svn": ("DOSBOX_SVN", ("dosbox",)),
        "dbx": ("DOSBOX_X", ("dosbox-x",)),
        "staging": ("DOSBOX_STAGING", ("dosbox-staging",)),
    }
    if emu not in key_map:
        raise ValueError(f"Unknown emulator '{emu}' (expected svn, dbx, staging)")
    conf_key, path_names = key_map[emu]
    conf_val = conf.get(conf_key, "")
    if conf_val:
        p = Path(conf_val)
        if p.is_file() and os.access(str(p), os.X_OK):
            return str(p)
        found = shutil.which(conf_val)
        if found:
            return found
    for name in path_names:
        found = shutil.which(name)
        if found:
            return found
    return None


def find_free_x_display(start: int = 90, end: int = 199) -> str:
    """Return the first unused X11 display string ':N' in [start, end]."""
    for n in range(start, end + 1):
        if not os.path.exists(f"/tmp/.X11-unix/X{n}") and not os.path.exists(
            f"/tmp/.X{n}-lock"
        ):
            return f":{n}"
    raise RuntimeError(f"No free X11 display found in :{start}..:{end}")


def shannon_entropy(data: bytes) -> float:
    """Compute Shannon entropy in bits per byte for the given buffer."""
    n = len(data)
    if n == 0:
        return 0.0
    counts = Counter(data)
    return -sum((c / n) * math.log2(c / n) for c in counts.values())


def parse_hex_int(val: str) -> int:
    val = val.strip()
    if val.lower().startswith("0x"):
        val = val[2:]
    return int(val, 16)


# ---------------------------------------------------------------------------
# Binary Inspection (`exe-info`, `exe-strings`, `exe-disasm`)
# ---------------------------------------------------------------------------

def _rva_to_offset(rva: int, sections: Sequence[Dict[str, Any]]) -> Optional[int]:
    for sec in sections:
        sec_rva = sec["rva"]
        span = max(sec["vsize"], sec["raw_size"])
        if sec_rva <= rva < sec_rva + span:
            off = sec["raw_off"] + (rva - sec_rva)
            return off if off < sec["raw_off"] + sec["raw_size"] else None
    return None


def _read_cstr(data: bytes, off: int, max_len: int = 256) -> str:
    if off < 0 or off >= len(data):
        return ""
    end = data.find(b"\x00", off, min(len(data), off + max_len))
    if end == -1:
        end = min(len(data), off + max_len)
    return data[off:end].decode("ascii", errors="replace")


def parse_binary_structure(data: bytes) -> Dict[str, Any]:
    """Parse MZ16, DOS/32 LE/LX, or Win32 PE32/PE32+ structure and markers."""
    info: Dict[str, Any] = {
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "format": "Raw/Unknown",
        "e_lfanew": None,
        "mz_header_bytes": None,
        "mz_entry": None,
        "extenders": [],
        "dynamic_ovls": [],
        "static_sst_markers": [],
        "pe_imports": [],
        "glide_dlls": [],
        "objects": [],
        "sections": [],
        "image_base": 0,
        "le_data_pages_off": 0,
        "le_page_size": 0,
    }

    if len(data) >= 28 and data[:2] == b"MZ":
        info["format"] = "MZ16"
        cparhdr = struct.unpack_from("<H", data, 0x08)[0]
        ip, cs = struct.unpack_from("<HH", data, 0x14)
        info["mz_header_bytes"] = cparhdr * 16
        info["mz_entry"] = f"{cs:04x}:{ip:04x}"

        if len(data) >= 0x40:
            (lfanew,) = struct.unpack_from("<I", data, 0x3C)
            info["e_lfanew"] = lfanew
            if 0x40 <= lfanew <= len(data) - 4:
                sig = data[lfanew : lfanew + 4]
                if sig == b"PE\x00\x00" and lfanew + 26 <= len(data):
                    _parse_pe(data, lfanew, info)
                elif sig in (b"LE\x00\x00", b"LX\x00\x00"):
                    info["format"] = "DOS/32 LE" if sig == b"LE\x00\x00" else "DOS/32 LX"
                    _parse_le_lx(data, lfanew, info)

    # Detect DOS extenders & packers cleanly (avoid false DOS/4G inside DOS/4GW only).
    exts: List[str] = []
    for pat, label in EXTENDER_SIGNATURES:
        if pat == b"DOS/4G":
            if b"DOS/4GW" in data:
                # Report DOS/4G alongside DOS/4GW only if a standalone non-W match exists.
                if re.search(rb"DOS/4G(?!W)", data):
                    exts.append(label)
            elif pat in data:
                exts.append(label)
        elif pat in data:
            exts.append(label)
    info["extenders"] = exts

    data_lower = data.lower()
    info["dynamic_ovls"] = [
        m.decode("ascii").upper() for m in DYNAMIC_OVL_MARKERS if m in data_lower
    ]
    info["static_sst_markers"] = [
        m.decode("ascii") for m in STATIC_SST_MARKERS if m in data
    ]
    return info


def _parse_le_lx(data: bytes, le_off: int, info: Dict[str, Any]) -> None:
    if le_off + 0x84 > len(data):
        return
    page_size = struct.unpack_from("<I", data, le_off + 0x28)[0] or 0x1000
    obj_tbl_rel = struct.unpack_from("<I", data, le_off + 0x40)[0]
    obj_cnt = struct.unpack_from("<I", data, le_off + 0x44)[0]
    data_pages_off = struct.unpack_from("<I", data, le_off + 0x80)[0]
    info["le_page_size"] = page_size
    info["le_data_pages_off"] = data_pages_off

    obj_tbl_off = le_off + obj_tbl_rel
    if obj_cnt > 256 or obj_tbl_off + obj_cnt * 24 > len(data):
        return
    objs: List[Dict[str, Any]] = []
    for i in range(obj_cnt):
        vsize, base, flags, pmap_idx, pmap_cnt, _ = struct.unpack_from(
            "<IIIIII", data, obj_tbl_off + i * 24
        )
        file_off = data_pages_off + (pmap_idx - 1) * page_size if pmap_idx >= 1 else 0
        raw_cap = pmap_cnt * page_size if pmap_cnt > 0 else 0
        raw_size = min(vsize, raw_cap, max(0, len(data) - file_off)) if file_off else 0
        objs.append(
            {
                "index": i + 1,
                "base": base,
                "vsize": vsize,
                "flags": flags,
                "pmap_idx": pmap_idx,
                "pmap_cnt": pmap_cnt,
                "file_off": file_off,
                "raw_size": raw_size,
            }
        )
    info["objects"] = objs


def _parse_pe(data: bytes, pe_off: int, info: Dict[str, Any]) -> None:
    machine, num_sec, _, _, _, opt_size, _ = struct.unpack_from(
        "<HHIIIHH", data, pe_off + 4
    )
    opt_off = pe_off + 24
    if opt_off + opt_size > len(data) or opt_size < 2:
        return
    magic = struct.unpack_from("<H", data, opt_off)[0]
    is_plus = magic == 0x20B
    info["format"] = "Win64 PE32+" if is_plus else "Win32 PE32"
    if is_plus and opt_size >= 120:
        info["image_base"] = struct.unpack_from("<Q", data, opt_off + 24)[0]
        dd_off = opt_off + 112
    elif not is_plus and opt_size >= 104:
        info["image_base"] = struct.unpack_from("<I", data, opt_off + 28)[0]
        dd_off = opt_off + 96
    else:
        dd_off = 0

    sec_off = opt_off + opt_size
    sections: List[Dict[str, Any]] = []
    for i in range(min(num_sec, 96)):
        entry_off = sec_off + i * 40
        if entry_off + 40 > len(data):
            break
        raw_name, vsize, rva, raw_size, raw_off, _, _, _, _, chars = struct.unpack_from(
            "<8sIIIIIIHHI", data, entry_off
        )
        name = raw_name.split(b"\x00", 1)[0].decode("ascii", errors="replace")
        sections.append(
            {
                "name": name,
                "vsize": vsize,
                "rva": rva,
                "raw_size": raw_size,
                "raw_off": raw_off,
                "chars": chars,
            }
        )
    info["sections"] = sections

    if dd_off and dd_off + 16 <= opt_off + opt_size:
        imp_rva, imp_size = struct.unpack_from("<II", data, dd_off + 8)
        if imp_rva and imp_size:
            imp_off = _rva_to_offset(imp_rva, sections)
            if imp_off is not None:
                imports: List[str] = []
                glide_dlls: List[str] = []
                pos = imp_off
                while pos + 20 <= len(data):
                    oft, _ts, _fc, name_rva, ft = struct.unpack_from("<IIIII", data, pos)
                    if oft == 0 and name_rva == 0 and ft == 0:
                        break
                    name_off = _rva_to_offset(name_rva, sections)
                    if name_off is not None:
                        dll = _read_cstr(data, name_off)
                        if dll:
                            imports.append(dll)
                            if GLIDE_DLL_RE.match(dll):
                                glide_dlls.append(dll)
                    pos += 20
                info["pe_imports"] = imports
                info["glide_dlls"] = glide_dlls


def _map_offset_to_vma(off: int, info: Dict[str, Any]) -> Optional[int]:
    for obj in info["objects"]:
        fo, rs = obj["file_off"], obj["raw_size"]
        if rs > 0 and fo <= off < fo + rs:
            return obj["base"] + (off - fo)
    for sec in info["sections"]:
        ro, rs = sec["raw_off"], sec["raw_size"]
        if rs > 0 and ro <= off < ro + rs:
            return info["image_base"] + sec["rva"] + (off - ro)
    return None


def cmd_exe_info(args: argparse.Namespace) -> int:
    records: List[Dict[str, Any]] = []
    for raw_path in args.files:
        p = Path(raw_path)
        if not p.is_file():
            print(f"Error: file not found: {p}", file=sys.stderr)
            return 2
        data = p.read_bytes()
        rec = parse_binary_structure(data)
        rec["path"] = str(p)
        rec["name"] = p.name
        if args.entropy:
            chunk_sz = 16 * 1024
            chunks = []
            for off in range(0, len(data), chunk_sz):
                blk = data[off : off + chunk_sz]
                chunks.append(
                    {
                        "start": off,
                        "end": off + len(blk),
                        "entropy": round(shannon_entropy(blk), 2),
                    }
                )
            rec["entropy_avg"] = round(shannon_entropy(data), 2)
            rec["entropy_chunks"] = chunks
        records.append(rec)

    identical_groups: Dict[str, List[str]] = {}
    for rec in records:
        identical_groups.setdefault(rec["sha256"], []).append(rec["name"])
    identical_pairs = [names for names in identical_groups.values() if len(names) > 1]

    if args.json:
        out_recs = []
        for r in records:
            copy = dict(r)
            if not args.full_hash:
                copy["sha256"] = copy["sha256"][:16]
            out_recs.append(copy)
        print(
            json.dumps(
                {"files": out_recs, "byte_identical_groups": identical_pairs}, indent=2
            )
        )
        return 0

    for rec in records:
        digest = rec["sha256"] if args.full_hash else rec["sha256"][:16]
        print(f"=== {rec['path']} ===")
        print(f"  Size       : {rec['size']:,} B")
        print(f"  SHA-256    : {digest}")
        ext_str = ", ".join(rec["extenders"]) if rec["extenders"] else "none"
        print(f"  Format     : {rec['format']}  (extenders/packers: {ext_str})")
        if rec["mz_entry"]:
            print(f"  MZ header  : hdr=0x{rec['mz_header_bytes']:x} entry={rec['mz_entry']} e_lfanew={hex(rec['e_lfanew']) if rec['e_lfanew'] is not None else 'n/a'}")
        ovls = ", ".join(rec["dynamic_ovls"]) or "none"
        sst = ", ".join(rec["static_sst_markers"]) or "none"
        print(f"  Glide DOS  : dynamic_ovl={ovls}  static_sst1={sst}")
        if rec["pe_imports"]:
            print(f"  PE imports : {', '.join(rec['pe_imports'])}")
        if rec["glide_dlls"]:
            print(f"  Glide DLLs : {', '.join(rec['glide_dlls'])}")
        if rec["objects"]:
            print(f"  LE objects : {len(rec['objects'])} (data_pages=0x{rec['le_data_pages_off']:x}, page=0x{rec['le_page_size']:x})")
            for obj in rec["objects"]:
                print(
                    f"    Obj {obj['index']}: base=0x{obj['base']:x} vsize=0x{obj['vsize']:x} "
                    f"flags=0x{obj['flags']:x} pmap={obj['pmap_idx']}..{obj['pmap_idx']+obj['pmap_cnt']-1 if obj['pmap_cnt'] else obj['pmap_idx']-1} "
                    f"file_off=0x{obj['file_off']:x} raw=0x{obj['raw_size']:x}"
                )
        if rec["sections"]:
            print(f"  PE sections: {len(rec['sections'])} (ImageBase=0x{rec['image_base']:x})")
            for sec in rec["sections"]:
                print(
                    f"    {sec['name']:<8s} rva=0x{sec['rva']:x} vsize=0x{sec['vsize']:x} "
                    f"raw_off=0x{sec['raw_off']:x} raw=0x{sec['raw_size']:x} chars=0x{sec['chars']:x}"
                )
        if args.entropy:
            print(f"  Entropy    : avg={rec['entropy_avg']:.2f} bits/byte")
            for c in rec["entropy_chunks"]:
                print(f"    0x{c['start']:06x}..0x{c['end']:06x}: {c['entropy']:.2f}")

    if args.compare or len(records) > 1:
        print("=== Comparison Summary ===")
        for group in identical_pairs:
            print(f"  Byte-identical : {' == '.join(group)}")
        if not identical_pairs and len(records) > 1:
            print("  Byte-identical : none")
        ref = records[0]
        for other in records[1:]:
            delta = other["size"] - ref["size"]
            print(
                f"  Diff ({ref['name']} vs {other['name']}): "
                f"size_delta={delta:+,d} B, same_bytes={ref['sha256'] == other['sha256']}, "
                f"fmt=({ref['format']} vs {other['format']})"
            )
    return 0


def cmd_exe_strings(args: argparse.Namespace) -> int:
    p = Path(args.file)
    if not p.is_file():
        print(f"Error: file not found: {p}", file=sys.stderr)
        return 2
    data = p.read_bytes()
    info = parse_binary_structure(data)

    pat_str = args.grep
    if args.preset:
        preset_pat = STRING_PRESETS[args.preset]
        pat_str = f"({pat_str})|({preset_pat})" if pat_str else preset_pat
    flags = 0 if args.case_sensitive else re.IGNORECASE
    filt_re = re.compile(pat_str, flags) if pat_str else None

    str_re = re.compile(rb"[ -~]{%d,}" % max(1, args.min_len))
    matches: List[Dict[str, Any]] = []
    for m in str_re.finditer(data):
        text = m.group().decode("ascii")
        if filt_re and not filt_re.search(text):
            continue
        off = m.start()
        vma = _map_offset_to_vma(off, info)
        matches.append({"offset": off, "vma": vma, "text": text})
        if len(matches) >= args.limit:
            break

    if args.json:
        print(json.dumps({"file": str(p), "count": len(matches), "matches": matches}, indent=2))
        return 0

    for item in matches:
        vma_s = f" vma=0x{item['vma']:06x}" if item["vma"] is not None else ""
        print(f"0x{item['offset']:06x}{vma_s}: {item['text']}")
    if len(matches) >= args.limit:
        print(f"... (capped at --limit {args.limit})")
    return 0


def _extract_disasm_blob(
    data: bytes, info: Dict[str, Any], obj_idx: int, sec_name: Optional[str], mode_override: Optional[int]
) -> Tuple[bytes, int, int, str]:
    fmt = info["format"]
    if sec_name or fmt.startswith("Win"):
        target = sec_name or ".text"
        for sec in info["sections"]:
            if sec["name"] == target:
                ro, rs = sec["raw_off"], sec["raw_size"]
                vma = info["image_base"] + sec["rva"]
                mode = mode_override or 32
                return data[ro : ro + rs], vma, mode, f"section {target}"
        raise ValueError(f"PE section '{target}' not found")

    if info["objects"]:
        idx = obj_idx - 1
        if idx < 0 or idx >= len(info["objects"]):
            raise ValueError(f"LE/LX object {obj_idx} out of range (1..{len(info['objects'])})")
        obj = info["objects"][idx]
        if obj["raw_size"] <= 0:
            raise ValueError(f"LE/LX object {obj_idx} has no backing file bytes")
        blob = data[obj["file_off"] : obj["file_off"] + obj["raw_size"]]
        mode = mode_override or 32
        return blob, obj["base"], mode, f"LE object {obj_idx}"

    hdr = info["mz_header_bytes"] or 0
    mode = mode_override or 16
    return data[hdr:], 0, mode, f"MZ16 payload (+0x{hdr:x})"


def cmd_exe_disasm(args: argparse.Namespace) -> int:
    objdump_bin = shutil.which("objdump")
    if not objdump_bin:
        print("Error: 'objdump' not found on PATH (install binutils).", file=sys.stderr)
        return 2

    p = Path(args.file)
    if not p.is_file():
        print(f"Error: file not found: {p}", file=sys.stderr)
        return 2
    data = p.read_bytes()
    info = parse_binary_structure(data)

    try:
        blob, vma, mode, desc = _extract_disasm_blob(
            data, info, args.object, args.section, args.mode
        )
    except ValueError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2

    arch = "i8086" if mode == 16 else "i386"
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=True) as tmp_bin:
        tmp_bin.write(blob)
        tmp_bin.flush()
        dis = subprocess.check_output(
            [
                objdump_bin,
                "-D",
                "-b",
                "binary",
                "-m",
                arch,
                f"--adjust-vma=0x{vma:x}",
                tmp_bin.name,
            ],
            text=True,
            errors="replace",
        )

    if args.raw_out:
        out_p = Path(args.raw_out)
        out_p.parent.mkdir(parents=True, exist_ok=True)
        out_p.write_text(dis, encoding="utf-8")

    lines = dis.splitlines()
    addr_re = re.compile(r"^\s*([0-9a-fA-F]+):")

    range_bounds: Optional[Tuple[int, int]] = None
    if args.range:
        if ":" not in args.range:
            print("Error: --range requires 0xSTART:0xEND", file=sys.stderr)
            return 2
        s_str, e_str = args.range.split(":", 1)
        range_bounds = (parse_hex_int(s_str), parse_hex_int(e_str))

    scoped: List[str] = []
    for l in lines:
        m = addr_re.match(l)
        if not m:
            continue
        addr = int(m.group(1), 16)
        if range_bounds and not (range_bounds[0] <= addr <= range_bounds[1]):
            continue
        scoped.append(l)

    pat_parts: List[str] = []
    if args.grep:
        pat_parts.append(args.grep)
    if args.preset:
        pat_parts.append(DISASM_PRESETS[args.preset])
    if args.callers:
        target = hex(parse_hex_int(args.callers))
        pat_parts.append(rf"\b(?:call|j[a-z]{{1,4}})\s+{re.escape(target)}(?:\s|$)")

    print(f"# Disassembly: {p} ({desc}, arch={arch}, base=0x{vma:x}, {len(blob):,} B)")
    if not pat_parts:
        for l in scoped[: args.limit]:
            print(l)
        if len(scoped) > args.limit:
            print(f"... ({len(scoped) - args.limit} more lines; capped at --limit {args.limit})")
        return 0

    filt = re.compile("|".join(f"(?:{x})" for x in pat_parts), re.IGNORECASE)
    hit_indices = [i for i, l in enumerate(scoped) if filt.search(l)]
    if not hit_indices:
        print("(no matching instructions)")
        return 0

    ctx = max(0, args.context)
    windows: List[Tuple[int, int]] = []
    for idx in hit_indices:
        lo = max(0, idx - ctx)
        hi = min(len(scoped) - 1, idx + ctx)
        if windows and lo <= windows[-1][1] + 1:
            windows[-1] = (windows[-1][0], hi)
        else:
            windows.append((lo, hi))

    emitted = 0
    for lo, hi in windows:
        if emitted >= args.limit:
            break
        print(f"--- window {lo}..{hi} ---")
        emitted += 1
        for i in range(lo, hi + 1):
            if emitted >= args.limit:
                print(f"... (capped at --limit {args.limit})")
                return 0
            mark = ">" if i in hit_indices else " "
            print(f"{mark} {scoped[i]}")
            emitted += 1
    return 0


# ---------------------------------------------------------------------------
# Pure-Stdlib Optical Disc Reader (`disc`)
# ---------------------------------------------------------------------------

def _find_case_insensitive_file(directory: Path, target_name: str) -> Optional[Path]:
    exact = directory / target_name
    if exact.is_file():
        return exact
    low = target_name.lower()
    if directory.is_dir():
        for item in sorted(directory.iterdir()):
            if item.is_file() and item.name.lower() == low:
                return item
    return None


def _msf_to_lba(msf: str) -> int:
    m, s, f = (int(part) for part in msf.split(":"))
    return (m * 60 + s) * 75 + f


def parse_cue_sheet(cue_path: Path) -> Tuple[Path, List[Dict[str, Any]]]:
    """Parse a .cue sheet and resolve its backing binary and tracks."""
    text = cue_path.read_text(encoding="utf-8", errors="replace")
    backing: Optional[Path] = None
    tracks: List[Dict[str, Any]] = []
    cur_file: Optional[Path] = None
    cur_track: Optional[Dict[str, Any]] = None

    for raw in text.splitlines():
        line = raw.strip()
        if not line:
            continue
        m_file = re.match(r'^FILE\s+(?:"([^"]+)"|(\S+))\s+\S+', line, re.IGNORECASE)
        if m_file:
            fname = Path(m_file.group(1) or m_file.group(2)).name
            resolved = _find_case_insensitive_file(cue_path.parent, fname)
            if not resolved:
                raise FileNotFoundError(
                    f"CUE backing file '{fname}' not found next to {cue_path}"
                )
            cur_file = resolved
            if backing is None:
                backing = resolved
            continue
        m_trk = re.match(r"^TRACK\s+(\d+)\s+(\S+)", line, re.IGNORECASE)
        if m_trk:
            cur_track = {
                "track": int(m_trk.group(1)),
                "mode": m_trk.group(2).upper(),
                "file": cur_file.name if cur_file else "",
                "index01_lba": 0,
            }
            tracks.append(cur_track)
            continue
        m_idx = re.match(r"^INDEX\s+01\s+(\d+:\d+:\d+)", line, re.IGNORECASE)
        if m_idx and cur_track is not None:
            cur_track["index01_lba"] = _msf_to_lba(m_idx.group(1))

    if backing is None:
        raise ValueError(f"No FILE directive found inside {cue_path}")
    return backing, tracks


def resolve_disc_image(image_path: Path) -> Tuple[Path, List[Dict[str, Any]], int]:
    """Resolve .cue / .mds / .iso / .bin / .mdf into (backing_path, tracks, start_lba)."""
    ext = image_path.suffix.lower()
    if ext == ".cue":
        backing, tracks = parse_cue_sheet(image_path)
        start_lba = tracks[0]["index01_lba"] if tracks else 0
        return backing, tracks, start_lba
    if ext == ".mds":
        mdf = _find_case_insensitive_file(image_path.parent, image_path.stem + ".mdf")
        if not mdf:
            raise FileNotFoundError(f"Sibling .mdf image not found for {image_path}")
        return mdf, [], 0
    if ext in (".iso", ".bin", ".mdf", ".img"):
        return image_path, [], 0
    raise ValueError(f"Unsupported disc image extension '{image_path.suffix}'")


class Iso9660Reader:
    """Pure-Python read-only ISO-9660 / Joliet optical image reader."""

    def __init__(self, image_path: Path, prefer_joliet: bool = True):
        self.source_path = image_path
        self.backing_path, self.tracks, self.track_start_lba = resolve_disc_image(image_path)
        self._fp = self.backing_path.open("rb")
        try:
            self.stride, self.data_offset, self.base_offset = self._detect_layout()
            pvd = self.read_sector(16)
            if pvd[0] != 1 or pvd[1:6] != b"CD001":
                raise ValueError("Invalid ISO-9660 Primary Volume Descriptor at LBA 16")
            self.volume_id = pvd[40:72].decode("ascii", errors="replace").strip()
            self.volume_space_size = struct.unpack_from("<I", pvd, 80)[0]
            self.block_size = struct.unpack_from("<H", pvd, 128)[0] or 2048
            self.root_extent = struct.unpack_from("<I", pvd, 158)[0]
            self.root_size = struct.unpack_from("<I", pvd, 166)[0]
            self.joliet = False

            if prefer_joliet:
                for lba in range(17, 32):
                    vd = self.read_sector(lba)
                    if vd[1:6] != b"CD001":
                        break
                    vtype = vd[0]
                    if vtype == 255:
                        break
                    if vtype == 2 and vd[88:91] in (b"%/@", b"%/C", b"%/E"):
                        self.root_extent = struct.unpack_from("<I", vd, 158)[0]
                        self.root_size = struct.unpack_from("<I", vd, 166)[0]
                        self.joliet = True
                        break
        except Exception:
            self._fp.close()
            raise

    def close(self) -> None:
        self._fp.close()

    def __enter__(self) -> "Iso9660Reader":
        return self

    def __exit__(self, *_exc: object) -> None:
        self.close()

    def _detect_layout(self) -> Tuple[int, int, int]:
        file_size = self.backing_path.stat().st_size
        base_candidates = [0]
        for stride, data_off in ISO_SECTOR_LAYOUTS:
            t_off = self.track_start_lba * stride
            if t_off and t_off not in base_candidates:
                base_candidates.append(t_off)
            for base in base_candidates:
                pos = base + 16 * stride + data_off
                if pos + 7 > file_size:
                    continue
                self._fp.seek(pos)
                hdr = self._fp.read(7)
                if hdr[:6] == b"\x01CD001" and hdr[6:7] == b"\x01":
                    return stride, data_off, base
        raise ValueError(
            f"Could not locate ISO-9660 PVD magic ('CD001') inside {self.backing_path}"
        )

    def read_sector(self, lba: int) -> bytes:
        pos = self.base_offset + lba * self.stride + self.data_offset
        self._fp.seek(pos)
        buf = self._fp.read(2048)
        if len(buf) < 2048:
            buf = buf + b"\x00" * (2048 - len(buf))
        return buf

    def read_extent(self, lba: int, byte_len: int) -> bytes:
        if byte_len <= 0:
            return b""
        n_sec = (byte_len + 2047) // 2048
        parts = [self.read_sector(lba + i) for i in range(n_sec)]
        return b"".join(parts)[:byte_len]

    def list_dir(self, dir_lba: Optional[int] = None, dir_size: Optional[int] = None, prefix: str = "") -> List[Dict[str, Any]]:
        if dir_lba is None or dir_size is None:
            dir_lba, dir_size = self.root_extent, self.root_size
        raw = self.read_extent(dir_lba, dir_size)
        entries: List[Dict[str, Any]] = []
        pos = 0
        while pos < len(raw):
            rec_len = raw[pos]
            if rec_len == 0:
                next_sec = ((pos // 2048) + 1) * 2048
                if next_sec >= len(raw):
                    break
                pos = next_sec
                continue
            rec = raw[pos : pos + rec_len]
            pos += rec_len
            if len(rec) < 34:
                continue
            ext_lba = struct.unpack_from("<I", rec, 2)[0]
            size = struct.unpack_from("<I", rec, 10)[0]
            yr = 1900 + rec[18]
            mo, dy, hh, mm, ss = rec[19], rec[20], rec[21], rec[22], rec[23]
            flags = rec[25]
            id_len = rec[32]
            raw_id = rec[33 : 33 + id_len]
            if raw_id in (b"\x00", b"\x01"):
                continue
            if self.joliet:
                usable = raw_id[: len(raw_id) - (len(raw_id) % 2)]
                name = usable.decode("utf-16-be", errors="replace")
            else:
                name = raw_id.decode("cp437", errors="replace")
            name = re.sub(r";\d+$", "", name)
            rel_path = f"{prefix}/{name}" if prefix else name
            entries.append(
                {
                    "name": name,
                    "path": rel_path,
                    "is_dir": bool(flags & 0x02),
                    "size": size,
                    "extent_lba": ext_lba,
                    "mtime": f"{yr:04d}-{mo:02d}-{dy:02d} {hh:02d}:{mm:02d}:{ss:02d}",
                }
            )
        return entries

    def walk(self, start_path: str = "", recursive: bool = True) -> List[Dict[str, Any]]:
        norm = start_path.replace("\\", "/").strip("/")
        cur_lba, cur_size, cur_prefix = self.root_extent, self.root_size, ""
        if norm:
            for part in norm.split("/"):
                children = self.list_dir(cur_lba, cur_size, cur_prefix)
                hit = next((c for c in children if c["name"].lower() == part.lower()), None)
                if not hit:
                    raise FileNotFoundError(f"Path '{start_path}' not found on disc")
                if not hit["is_dir"]:
                    return [hit]
                cur_lba, cur_size, cur_prefix = hit["extent_lba"], hit["size"], hit["path"]

        out: List[Dict[str, Any]] = []
        queue: List[Tuple[int, int, str]] = [(cur_lba, cur_size, cur_prefix)]
        while queue:
            lba, sz, pref = queue.pop(0)
            for item in self.list_dir(lba, sz, pref):
                out.append(item)
                if recursive and item["is_dir"]:
                    queue.append((item["extent_lba"], item["size"], item["path"]))
        return out

    def resolve_entry(self, path_str: str) -> Dict[str, Any]:
        norm = path_str.replace("\\", "/").strip("/")
        if not norm:
            return {
                "name": "",
                "path": "",
                "is_dir": True,
                "size": self.root_size,
                "extent_lba": self.root_extent,
                "mtime": "",
            }
        parts = norm.split("/")
        cur_lba, cur_size, cur_prefix = self.root_extent, self.root_size, ""
        for idx, part in enumerate(parts):
            children = self.list_dir(cur_lba, cur_size, cur_prefix)
            hit = next((c for c in children if c["name"].lower() == part.lower()), None)
            if not hit:
                raise FileNotFoundError(f"Path '{path_str}' not found on disc")
            if idx == len(parts) - 1:
                return hit
            if not hit["is_dir"]:
                raise NotADirectoryError(f"'{hit['path']}' is not a directory")
            cur_lba, cur_size, cur_prefix = hit["extent_lba"], hit["size"], hit["path"]
        raise FileNotFoundError(path_str)


def _disc_via_dosbox_extract(image_path: Path, dos_pattern: str, out_dir: Path, emu: str) -> None:
    bin_path = discover_dosbox(emu)
    if not bin_path:
        raise RuntimeError(f"DOSBox emulator '{emu}' not found for --via-dosbox")
    out_dir.mkdir(parents=True, exist_ok=True)
    win_pat = dos_pattern.replace("/", "\\").lstrip("\\")
    autoexec_lines = [
        f'mount c "{out_dir}"',
        f'imgmount d "{image_path}" -t iso',
        f"copy d:\\{win_pat} c:\\",
        "exit",
    ]
    conf_text = build_dosbox_conf(
        emu=emu,
        memsize=16,
        cycles="max",
        output="surface",
        autoexec_lines=autoexec_lines,
    )
    with tempfile.TemporaryDirectory(prefix="dos_diag_iso_") as tmp_s:
        conf_p = Path(tmp_s) / "iso.conf"
        conf_p.write_text(conf_text, encoding="utf-8")
        env = build_clean_sdl_env(None, {}, use_x11=False)
        args = [bin_path, "-conf", str(conf_p)]
        if emu == "dbx":
            args.append("-nopromptfolder")
        subprocess.run(args, env=env, check=True, timeout=20, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def cmd_disc(args: argparse.Namespace) -> int:
    img_path = Path(args.image)
    if not img_path.exists():
        print(f"Error: disc image not found: {img_path}", file=sys.stderr)
        return 2

    if args.action == "extract" and getattr(args, "via_dosbox", False):
        _disc_via_dosbox_extract(img_path, args.target, Path(args.out), args.emu)
        print(f"Extracted via DOSBox to {args.out}")
        return 0

    try:
        with Iso9660Reader(img_path, prefer_joliet=not args.no_joliet) as reader:
            if args.action == "info":
                root_entries = reader.list_dir()
                data_trks = sum(1 for t in reader.tracks if t["mode"] != "AUDIO")
                audio_trks = sum(1 for t in reader.tracks if t["mode"] == "AUDIO")
                payload = {
                    "source": str(img_path),
                    "backing": str(reader.backing_path),
                    "backing_size": reader.backing_path.stat().st_size,
                    "sector_stride": reader.stride,
                    "data_offset": reader.data_offset,
                    "base_offset": reader.base_offset,
                    "volume_id": reader.volume_id,
                    "volume_blocks": reader.volume_space_size,
                    "joliet": reader.joliet,
                    "tracks": reader.tracks,
                    "root_entry_count": len(root_entries),
                }
                if args.json:
                    print(json.dumps(payload, indent=2))
                    return 0
                print(f"=== {img_path} ===")
                print(f"  Backing    : {reader.backing_path} ({payload['backing_size']:,} B)")
                print(f"  Layout     : stride={reader.stride} data_off={reader.data_offset} base_off={reader.base_offset}")
                print(f"  Volume ID  : {reader.volume_id or '<empty>'} (Joliet={reader.joliet}, blocks={reader.volume_space_size})")
                if reader.tracks:
                    print(f"  CUE Tracks : {len(reader.tracks)} total ({data_trks} data, {audio_trks} audio)")
                    for t in reader.tracks:
                        print(f"    Track {t['track']:02d}: {t['mode']:<12s} INDEX01 LBA={t['index01_lba']}")
                print(f"  Root items : {len(root_entries)}")
                return 0

            if args.action == "ls":
                entries = reader.walk(args.subpath or "", recursive=args.recursive)
                if args.glob:
                    pat = args.glob.lower()
                    entries = [
                        e
                        for e in entries
                        if fnmatch.fnmatch(e["name"].lower(), pat)
                        or fnmatch.fnmatch(e["path"].lower(), pat)
                    ]
                if args.json:
                    print(json.dumps({"entries": entries}, indent=2))
                    return 0
                for e in entries:
                    kind = "<DIR>" if e["is_dir"] else f"{e['size']:>10,d}"
                    print(f"{e['mtime']}  {kind:>10s}  {e['path']}")
                return 0

            if args.action == "cat":
                entry = reader.resolve_entry(args.target)
                if entry["is_dir"]:
                    print(f"Error: '{entry['path']}' is a directory", file=sys.stderr)
                    return 2
                raw = reader.read_extent(entry["extent_lba"], min(entry["size"], args.max_bytes))
                try:
                    text = raw.decode("utf-8")
                except UnicodeDecodeError:
                    text = raw.decode("cp437", errors="replace")
                sys.stdout.write(text)
                if text and not text.endswith("\n"):
                    sys.stdout.write("\n")
                if entry["size"] > args.max_bytes:
                    print(f"... (truncated at {args.max_bytes} of {entry['size']} bytes)")
                return 0

            if args.action == "extract":
                out_dir = Path(args.out)
                out_dir.mkdir(parents=True, exist_ok=True)
                target_norm = args.target.replace("\\", "/").strip("/")
                extracted: List[str] = []
                if any(ch in target_norm for ch in "*?["):
                    pat = target_norm.lower()
                    files = [
                        e
                        for e in reader.walk("", recursive=True)
                        if not e["is_dir"]
                        and (fnmatch.fnmatch(e["path"].lower(), pat) or fnmatch.fnmatch(e["name"].lower(), pat))
                    ]
                else:
                    entry = reader.resolve_entry(target_norm)
                    if entry["is_dir"]:
                        files = [e for e in reader.walk(target_norm, recursive=True) if not e["is_dir"]]
                    else:
                        files = [entry]

                if not files:
                    print(f"Error: no files matched '{args.target}'", file=sys.stderr)
                    return 2

                for e in files:
                    rel = Path(e["name"]) if args.flat else Path(e["path"])
                    dest = out_dir / rel
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    dest.write_bytes(reader.read_extent(e["extent_lba"], e["size"]))
                    extracted.append(str(dest))

                if args.json:
                    print(json.dumps({"extracted": extracted}, indent=2))
                else:
                    print(f"Extracted {len(extracted)} file(s) to {out_dir}:")
                    for item in extracted[:30]:
                        print(f"  {item}")
                    if len(extracted) > 30:
                        print(f"  ... ({len(extracted) - 30} more)")
                return 0
    except (FileNotFoundError, NotADirectoryError, ValueError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2
    return 0


# ---------------------------------------------------------------------------
# Pure-Stdlib Image Decoder & Analyzer (`img-analyze`)
# ---------------------------------------------------------------------------

def _skip_ppm_ws(data: bytes, pos: int) -> int:
    n = len(data)
    while pos < n:
        ch = data[pos : pos + 1]
        if ch in b" \t\r\n":
            pos += 1
        elif ch == b"#":
            nl = data.find(b"\n", pos)
            pos = n if nl == -1 else nl + 1
        else:
            break
    return pos


def _read_ppm_tok(data: bytes, pos: int) -> Tuple[str, int]:
    pos = _skip_ppm_ws(data, pos)
    start = pos
    n = len(data)
    while pos < n and data[pos : pos + 1] not in b" \t\r\n#":
        pos += 1
    if start == pos:
        raise ValueError("Unexpected EOF parsing PPM header")
    return data[start:pos].decode("ascii"), pos


def read_ppm_p6(path: Path) -> Tuple[int, int, bytes]:
    data = path.read_bytes()
    magic, pos = _read_ppm_tok(data, 0)
    if magic != "P6":
        raise ValueError(f"{path}: expected P6 PPM, got {magic!r}")
    w_s, pos = _read_ppm_tok(data, pos)
    h_s, pos = _read_ppm_tok(data, pos)
    maxv_s, pos = _read_ppm_tok(data, pos)
    w, h, maxv = int(w_s), int(h_s), int(maxv_s)
    if w <= 0 or h <= 0 or maxv not in (255, 65535):
        raise ValueError(f"{path}: unsupported PPM geometry {w}x{h} maxval={maxv}")
    if pos >= len(data) or data[pos : pos + 1] not in b" \t\r\n":
        raise ValueError(f"{path}: missing separator after PPM maxval")
    pos += 1
    pix = data[pos:]
    if maxv == 255:
        need = w * h * 3
        if len(pix) < need:
            raise ValueError(f"{path}: truncated PPM pixel payload")
        return w, h, pix[:need]
    need = w * h * 6
    if len(pix) < need:
        raise ValueError(f"{path}: truncated 16-bit PPM payload")
    out = bytearray(w * h * 3)
    for i in range(w * h * 3):
        out[i] = pix[i * 2]
    return w, h, bytes(out)


def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_png_rgb(path: Path) -> Tuple[int, int, bytes]:
    """Decode non-interlaced 8-bit PNG (types 0, 2, 3, 4, 6) into raw RGB bytes."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a valid PNG signature")
    pos = 8
    ihdr: Optional[bytes] = None
    plte: Optional[bytes] = None
    idat_parts: List[bytes] = []

    while pos + 8 <= len(data):
        length, ctype = struct.unpack_from(">I4s", data, pos)
        pos += 8
        cdata = data[pos : pos + length]
        pos += length + 4  # skip chunk data + CRC32
        if ctype == b"IHDR":
            ihdr = cdata
        elif ctype == b"PLTE":
            plte = cdata
        elif ctype == b"IDAT":
            idat_parts.append(cdata)
        elif ctype == b"IEND":
            break

    if not ihdr or len(ihdr) != 13:
        raise ValueError(f"{path}: missing or invalid IHDR")
    w, h, depth, ctype_i, comp, filt, interlace = struct.unpack(">IIBBBBB", ihdr)
    if comp != 0 or filt != 0 or interlace != 0:
        raise ValueError(f"{path}: interlaced or unsupported PNG compression/filter")
    if depth != 8 or ctype_i not in (0, 2, 3, 4, 6):
        raise ValueError(f"{path}: unsupported PNG bit_depth={depth} color_type={ctype_i}")

    spp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype_i]
    stride = w * spp
    raw = zlib.decompress(b"".join(idat_parts))
    if len(raw) < h * (1 + stride):
        raise ValueError(f"{path}: truncated PNG IDAT payload")

    out = bytearray(w * h * 3)
    prev = bytearray(stride)
    recon = bytearray(stride)
    rpos = 0
    opos = 0

    for _y in range(h):
        ftype = raw[rpos]
        rpos += 1
        row = raw[rpos : rpos + stride]
        rpos += stride
        if ftype == 0:
            recon[:] = row
        elif ftype == 1:
            for x in range(stride):
                a = recon[x - spp] if x >= spp else 0
                recon[x] = (row[x] + a) & 0xFF
        elif ftype == 2:
            for x in range(stride):
                recon[x] = (row[x] + prev[x]) & 0xFF
        elif ftype == 3:
            for x in range(stride):
                a = recon[x - spp] if x >= spp else 0
                recon[x] = (row[x] + ((a + prev[x]) >> 1)) & 0xFF
        elif ftype == 4:
            for x in range(stride):
                a = recon[x - spp] if x >= spp else 0
                b = prev[x]
                c = prev[x - spp] if x >= spp else 0
                recon[x] = (row[x] + _paeth(a, b, c)) & 0xFF
        else:
            raise ValueError(f"{path}: unknown PNG scanline filter {ftype}")

        prev[:] = recon
        if ctype_i == 2:
            out[opos : opos + w * 3] = recon
            opos += w * 3
        elif ctype_i == 6:
            for x in range(0, stride, 4):
                out[opos] = recon[x]
                out[opos + 1] = recon[x + 1]
                out[opos + 2] = recon[x + 2]
                opos += 3
        elif ctype_i == 0:
            for v in recon:
                out[opos] = out[opos + 1] = out[opos + 2] = v
                opos += 3
        elif ctype_i == 4:
            for x in range(0, stride, 2):
                v = recon[x]
                out[opos] = out[opos + 1] = out[opos + 2] = v
                opos += 3
        elif ctype_i == 3:
            if not plte:
                raise ValueError(f"{path}: indexed PNG missing PLTE")
            for idx in recon:
                p_off = idx * 3
                out[opos : opos + 3] = plte[p_off : p_off + 3]
                opos += 3

    return w, h, bytes(out)


def read_image_rgb(path: Path) -> Tuple[int, int, bytes]:
    ext = path.suffix.lower()
    if ext == ".png":
        return read_png_rgb(path)
    if ext == ".ppm":
        return read_ppm_p6(path)
    raise ValueError(f"{path}: unsupported image extension '{path.suffix}' (supported: .png, .ppm)")


def parse_bucket_spec(spec: str) -> Tuple[str, Tuple[int, int, int, int, int, int]]:
    if "=" not in spec:
        raise ValueError(f"Invalid --bucket '{spec}' (expected NAME=r0-r1,g0-g1,b0-b1)")
    name, ranges = spec.split("=", 1)
    parts = ranges.split(",")
    if len(parts) != 3:
        raise ValueError(f"Invalid --bucket '{spec}' (expected 3 channel ranges)")
    bounds: List[int] = []
    for part in parts:
        if "-" not in part:
            raise ValueError(f"Invalid channel range '{part}' in --bucket")
        lo_s, hi_s = part.split("-", 1)
        lo, hi = int(lo_s), int(hi_s)
        bounds.extend([lo, hi])
    return name.strip(), (bounds[0], bounds[1], bounds[2], bounds[3], bounds[4], bounds[5])


def analyze_image(
    path: Path,
    custom_buckets: Optional[Dict[str, Tuple[int, int, int, int, int, int]]] = None,
    black_thresh: int = 8,
) -> Dict[str, Any]:
    w, h, rgb = read_image_rgb(path)
    buckets = dict(COLOR_BUCKETS)
    if custom_buckets:
        buckets.update(custom_buckets)
    counts = {k: 0 for k in buckets}

    total = w * h
    nonblack = 0
    min_x, min_y = w, h
    max_x, max_y = -1, -1
    r0, g0, b0 = rgb[0], rgb[1], rgb[2]
    solid = True

    idx = 0
    for y in range(h):
        for x in range(w):
            r = rgb[idx]
            g = rgb[idx + 1]
            b = rgb[idx + 2]
            idx += 3
            if solid and (r != r0 or g != g0 or b != b0):
                solid = False
            if r > black_thresh or g > black_thresh or b > black_thresh:
                nonblack += 1
                if x < min_x:
                    min_x = x
                if x > max_x:
                    max_x = x
                if y < min_y:
                    min_y = y
                if y > max_y:
                    max_y = y
            for bname, (rl, rh, gl, gh, bl, bh) in buckets.items():
                if rl <= r <= rh and gl <= g <= gh and bl <= b <= bh:
                    counts[bname] += 1

    if max_x >= min_x and max_y >= min_y:
        bbox = [min_x, min_y, max_x, max_y]
        bw = max_x - min_x + 1
        bh = max_y - min_y + 1
        bbox_pct = round(100.0 * (bw * bh) / total, 2)
    else:
        bbox = None
        bw = bh = 0
        bbox_pct = 0.0

    return {
        "path": str(path),
        "width": w,
        "height": h,
        "pixels": total,
        "rgb_sha256": hashlib.sha256(rgb).hexdigest()[:16],
        "all_black": nonblack == 0,
        "solid_color": [r0, g0, b0] if solid else None,
        "nonblack_pixels": nonblack,
        "nonblack_pct": round(100.0 * nonblack / total, 2),
        "bbox": bbox,
        "bbox_w": bw,
        "bbox_h": bh,
        "bbox_coverage_pct": bbox_pct,
        "buckets": counts,
    }


def compute_rgb_diff(path_a: Path, path_b: Path) -> Dict[str, Any]:
    wa, ha, rgba = read_image_rgb(path_a)
    wb, hb, rgbb = read_image_rgb(path_b)
    if (wa, ha) != (wb, hb):
        return {
            "a": str(path_a),
            "b": str(path_b),
            "dimension_mismatch": f"{wa}x{ha} vs {wb}x{hb}",
        }
    total = wa * ha
    changed = 0
    abs_sum = 0
    for i in range(0, len(rgba), 3):
        dr = abs(rgba[i] - rgbb[i])
        dg = abs(rgba[i + 1] - rgbb[i + 1])
        db = abs(rgba[i + 2] - rgbb[i + 2])
        if dr or dg or db:
            changed += 1
            abs_sum += dr + dg + db
    return {
        "a": str(path_a),
        "b": str(path_b),
        "changed_pixels": changed,
        "changed_pct": round(100.0 * changed / total, 2),
        "mae": round(abs_sum / (total * 3), 3),
    }


def cmd_img_analyze(args: argparse.Namespace) -> int:
    custom: Dict[str, Tuple[int, int, int, int, int, int]] = {}
    try:
        for spec in args.bucket or []:
            k, bounds = parse_bucket_spec(spec)
            custom[k] = bounds
    except ValueError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2

    results: List[Dict[str, Any]] = []
    for raw_p in args.images:
        p = Path(raw_p)
        if not p.is_file():
            print(f"Error: image not found: {p}", file=sys.stderr)
            return 2
        try:
            results.append(analyze_image(p, custom_buckets=custom, black_thresh=args.black_thresh))
        except (ValueError, zlib.error) as exc:
            print(f"Error decoding {p}: {exc}", file=sys.stderr)
            return 2

    diffs: List[Dict[str, Any]] = []
    if args.diff and len(args.images) >= 2:
        ref = Path(args.images[0])
        for cand in args.images[1:]:
            diffs.append(compute_rgb_diff(ref, Path(cand)))

    if args.json:
        print(json.dumps({"images": results, "diffs": diffs}, indent=2))
        return 0

    for res in results:
        bbox_s = (
            f"{res['bbox'][0]},{res['bbox'][1]}..{res['bbox'][2]},{res['bbox'][3]} "
            f"({res['bbox_w']}x{res['bbox_h']}, {res['bbox_coverage_pct']}%)"
            if res["bbox"]
            else "none (ALL BLACK)"
        )
        print(
            f"{res['path']} [{res['width']}x{res['height']} sha={res['rgb_sha256']}]: "
            f"nonblack={res['nonblack_pct']}% bbox={bbox_s} solid={res['solid_color']}"
        )
        bk_str = " ".join(f"{k}={v}" for k, v in res["buckets"].items() if v > 0 or k in custom)
        if bk_str:
            print(f"  buckets: {bk_str}")

    for d in diffs:
        if "dimension_mismatch" in d:
            print(f"diff {d['a']} vs {d['b']}: MISMATCH {d['dimension_mismatch']}")
        else:
            print(
                f"diff {d['a']} vs {d['b']}: changed={d['changed_pct']}% "
                f"({d['changed_pixels']} px) mae={d['mae']}"
            )
    return 0


# ---------------------------------------------------------------------------
# Headless DOSBox Runner & Probe (`dosbox-run`, `dosbox-probe`)
# ---------------------------------------------------------------------------

def build_clean_sdl_env(
    display: Optional[str],
    extra_env: Dict[str, str],
    use_x11: bool,
) -> Dict[str, str]:
    """Return a clean Wayland-stripped environment for headless DOSBox runs."""
    env = os.environ.copy()
    for var in ("WAYLAND_DISPLAY", "XAUTHORITY", "EGL_PLATFORM"):
        env.pop(var, None)
    env["SDL_AUDIODRIVER"] = "dummy"
    if use_x11:
        if display:
            env["DISPLAY"] = display
        env["SDL_VIDEODRIVER"] = "x11"
    else:
        env["SDL_VIDEODRIVER"] = "dummy"
    env.update(extra_env)
    return env


DOS_BUILTINS = frozenset(
    {
        "call",
        "command",
        "command.com",
        "cd",
        "chdir",
        "md",
        "mkdir",
        "rd",
        "rmdir",
        "set",
        "path",
        "prompt",
        "echo",
        "cls",
        "dir",
        "ls",
        "type",
        "copy",
        "xcopy",
        "move",
        "ren",
        "rename",
        "del",
        "erase",
        "attrib",
        "ver",
        "vol",
        "date",
        "time",
        "mem",
        "pause",
        "rem",
        "if",
        "for",
        "goto",
        "shift",
        "lh",
        "loadhigh",
        "exit",
        "mount",
        "imgmount",
        "boot",
        "config",
        "cycles",
        "mixer",
        "intro",
        "help",
        "keyb",
        "loadfix",
        "rescan",
        "subst",
        "serial",
        "parallel",
        "imgmake",
    }
)


def normalize_dos_command(raw: str) -> str:
    """Wrap `.bat` and extensionless commands with `call` so later [autoexec] lines run."""
    line = raw.strip()
    if not line:
        return ""

    prefix_at = ""
    body = line
    if body.startswith("@"):
        prefix_at = "@"
        body = body[1:].lstrip()

    if body.startswith("::"):
        return line

    if body.startswith('"') and '"' in body[1:]:
        tok = body[1 : body.index('"', 1)]
    else:
        tok = body.split(None, 1)[0]
    low = tok.lower()

    if re.fullmatch(r"[a-z]:", low):
        return line
    if low.endswith((".exe", ".com")):
        return line
    if low.endswith(".bat"):
        return f"{prefix_at}call {body}"
    if low in DOS_BUILTINS or low.startswith(("cd\\", "cd/", "cd.")):
        return line

    base = low.rsplit("/", 1)[-1].rsplit("\\", 1)[-1]
    if base and "." not in base:
        return f"{prefix_at}call {body}"
    return line


def build_dosbox_conf(
    emu: str,
    memsize: int = 32,
    cycles: str = "max",
    core: str = "auto",
    output: str = "surface",
    glide: bool = False,
    overrides: Sequence[str] = (),
    autoexec_lines: Sequence[str] = (),
) -> str:
    """Build minimal DOSBox config INI text with arbitrary overrides and [autoexec]."""
    sections: Dict[str, Dict[str, str]] = {
        "dosbox": {"memsize": str(memsize)},
        "sdl": {"fullscreen": "false", "output": output},
        "cpu": {"core": core, "cycles": cycles},
    }
    if emu == "dbx":
        sections["voodoo"] = {"glide": "true" if glide else "false"}
    elif emu == "svn":
        sections["glide"] = {"glide": "true" if glide else "false"}

    for spec in overrides:
        if "=" not in spec or "." not in spec.split("=", 1)[0]:
            raise ValueError(f"Invalid --set '{spec}' (expected section.key=value)")
        lhs, val = spec.split("=", 1)
        sec, key = lhs.split(".", 1)
        sections.setdefault(sec.strip().lower(), {})[key.strip()] = val.strip()

    lines: List[str] = []
    for sec, kvs in sections.items():
        lines.append(f"[{sec}]")
        for k, v in kvs.items():
            lines.append(f"{k} = {v}")
        lines.append("")
    if autoexec_lines:
        lines.append("[autoexec]")
        lines.extend(autoexec_lines)
        lines.append("")
    return "\n".join(lines)


def parse_step(spec: str) -> Dict[str, Any]:
    """Parse one scripted automation step for `dosbox-run`."""
    if ":" not in spec:
        raise ValueError(f"Invalid --step '{spec}' (missing ':')")
    action, arg = spec.split(":", 1)
    action = action.strip().lower()
    if action == "wait":
        return {"action": "wait", "seconds": float(arg)}
    if action == "wait-file":
        timeout_s = 15.0
        rel = arg
        if ":" in arg:
            head, tail = arg.rsplit(":", 1)
            try:
                timeout_s = float(tail)
                rel = head
            except ValueError:
                rel = arg
        if not rel.strip():
            raise ValueError(f"Empty path in --step '{spec}'")
        return {"action": "wait-file", "path": rel.strip(), "timeout": timeout_s}
    if action == "key":
        return {"action": "key", "keysym": arg.strip()}
    if action == "keys":
        delay_s = 0.5
        keys_part = arg
        if ":" in arg:
            keys_part, tail = arg.rsplit(":", 1)
            delay_s = float(tail)
        keys = [k.strip() for k in keys_part.split(",") if k.strip()]
        if not keys:
            raise ValueError(f"Empty key list in --step '{spec}'")
        return {"action": "keys", "keys": keys, "delay": delay_s}
    if action == "type":
        return {"action": "type", "text": arg}
    if action == "move":
        parts = arg.split(",")
        if len(parts) != 2:
            raise ValueError(f"Invalid move coordinates '{spec}' (expected x,y)")
        return {"action": "move", "x": int(parts[0]), "y": int(parts[1])}
    if action == "click":
        btn = 1
        coords = arg
        if ":" in arg:
            coords, btn_s = arg.split(":", 1)
            btn = int(btn_s)
        parts = coords.split(",")
        if len(parts) != 2:
            raise ValueError(f"Invalid click coordinates '{spec}' (expected x,y[:btn])")
        return {"action": "click", "x": int(parts[0]), "y": int(parts[1]), "btn": btn}
    if action == "shot":
        if not arg.strip():
            raise ValueError(f"Empty output path in --step '{spec}'")
        return {"action": "shot", "out": arg.strip()}
    raise ValueError(f"Unknown --step action '{action}'")


def find_ci_rel_path(root: Path, rel_path: str) -> Optional[Path]:
    """Resolve relative path inside root case-insensitively (slashes/backslashes)."""
    cur = root
    for comp in [c for c in rel_path.replace("\\", "/").split("/") if c]:
        exact = cur / comp
        if exact.exists():
            cur = exact
            continue
        low = comp.lower()
        hit = None
        if cur.is_dir():
            for child in cur.iterdir():
                if child.name.lower() == low:
                    hit = child
                    break
        if hit is None:
            return None
        cur = hit
    return cur


def _copy_sandbox_tree(src: Path, dst: Path, includes: Sequence[str]) -> None:
    if not includes:
        shutil.copytree(src, dst, dirs_exist_ok=True)
        return
    for rel in includes:
        s_item = find_ci_rel_path(src, rel)
        if not s_item:
            raise FileNotFoundError(f"--sandbox-include path not found: {src / rel}")
        d_item = dst / s_item.relative_to(src)
        if s_item.is_dir():
            shutil.copytree(s_item, d_item, dirs_exist_ok=True)
        else:
            d_item.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(s_item, d_item)


def _grab_x11_frame(disp: str, screen: str, out_path: Path, env: Dict[str, str]) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg:
        subprocess.run(
            [
                ffmpeg,
                "-y",
                "-f",
                "x11grab",
                "-video_size",
                screen,
                "-i",
                disp,
                "-vframes",
                "1",
                str(out_path),
            ],
            env=env,
            check=True,
            timeout=10,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        return
    im_import = shutil.which("import")
    if im_import:
        subprocess.run(
            [im_import, "-window", "root", str(out_path)],
            env=env,
            check=True,
            timeout=10,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        return
    raise RuntimeError("Neither 'ffmpeg' nor ImageMagick 'import' is installed to capture Xvfb frames")


def _parse_kv_list(specs: Sequence[str], flag_name: str) -> Dict[str, str]:
    out: Dict[str, str] = {}
    for item in specs:
        if "=" not in item:
            raise ValueError(f"Invalid {flag_name} '{item}' (expected KEY=VAL)")
        k, v = item.split("=", 1)
        out[k] = v
    return out


def cmd_dosbox_run(args: argparse.Namespace) -> int:
    conf_data = load_launcher_conf()
    emu_bin = discover_dosbox(args.emu, args.emu_bin, conf_data)
    if not emu_bin and not args.dry_run:
        print(f"Error: DOSBox binary for '{args.emu}' not found", file=sys.stderr)
        return 2

    step_specs = list(args.step or [])
    if args.steps_file:
        sf = Path(args.steps_file)
        if not sf.is_file():
            print(f"Error: --steps-file not found: {sf}", file=sys.stderr)
            return 2
        for raw in sf.read_text(encoding="utf-8", errors="replace").splitlines():
            line = raw.strip()
            if line and not line.startswith("#"):
                step_specs.append(line)

    try:
        steps = [parse_step(s) for s in step_specs]
        host_env_extra = _parse_kv_list(args.env or [], "--env")
        dos_env_pairs = args.dos_env or []
        for item in dos_env_pairs:
            if "=" not in item:
                raise ValueError(f"Invalid --dos-env '{item}' (expected KEY=VAL)")
        build_dosbox_conf(
            emu=args.emu,
            memsize=args.memsize,
            cycles=args.cycles,
            core=args.core,
            output=args.output,
            glide=(args.glide == "true"),
            overrides=args.set or [],
        )
    except ValueError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2

    needs_x11 = any(s["action"] in ("shot", "key", "keys", "type", "move", "click") for s in steps)
    display_mode = args.display_mode
    if display_mode == "auto":
        display_mode = "xvfb" if needs_x11 else "dummy"
    use_x11 = display_mode == "xvfb"

    if use_x11 and not args.dry_run:
        if not shutil.which("Xvfb"):
            print("Error: 'Xvfb' is required for GUI/screenshot steps", file=sys.stderr)
            return 2
        if any(s["action"] in ("key", "keys", "type", "move", "click") for s in steps) and not shutil.which("xdotool"):
            print("Error: 'xdotool' is required for key/type/move/click steps", file=sys.stderr)
            return 2

    tmp_root = Path(tempfile.mkdtemp(prefix="dos_diag_run_"))
    xvfb_proc: Optional[subprocess.Popen[bytes]] = None
    db_proc: Optional[subprocess.Popen[bytes]] = None
    shots: List[Dict[str, Any]] = []
    rc = 0
    timed_out = False

    try:
        mount_c: Optional[Path] = None
        if args.mount_c:
            mount_c = Path(args.mount_c)
            if not mount_c.is_dir():
                print(f"Error: --mount-c directory does not exist: {mount_c}", file=sys.stderr)
                return 2
        elif args.sandbox_copy:
            src_c = Path(args.sandbox_copy)
            if not src_c.is_dir():
                print(f"Error: --sandbox-copy directory does not exist: {src_c}", file=sys.stderr)
                return 2
            mount_c = tmp_root / "c_drive"
            mount_c.mkdir(parents=True, exist_ok=True)
            _copy_sandbox_tree(src_c, mount_c, args.sandbox_include or [])
        else:
            mount_c = tmp_root / "c_drive"
            mount_c.mkdir(parents=True, exist_ok=True)

        autoexec_lines: List[str] = [f'mount c "{mount_c}"']
        if args.cdimg:
            autoexec_lines.append(f'imgmount d "{args.cdimg}" -t iso')
        if args.ovl_dir:
            autoexec_lines.extend([f'mount v "{args.ovl_dir}"', "set PATH=%PATH%;V:\\"])
        autoexec_lines.append(args.start_drive)
        for kv in dos_env_pairs:
            autoexec_lines.append(f"set {kv}")
        norm_cmds: List[str] = []
        for c in args.cmd or []:
            norm_c = normalize_dos_command(c)
            if norm_c:
                norm_cmds.append(norm_c)
        if args.exit:
            while norm_cmds and norm_cmds[-1].strip().lower() in ("exit", "@exit"):
                norm_cmds.pop()
            norm_cmds.append("exit")
        autoexec_lines.extend(norm_cmds)

        conf_text = build_dosbox_conf(
            emu=args.emu,
            memsize=args.memsize,
            cycles=args.cycles,
            core=args.core,
            output=args.output,
            glide=(args.glide == "true"),
            overrides=args.set or [],
            autoexec_lines=autoexec_lines,
        )
        conf_path = tmp_root / "dosbox.conf"
        conf_path.write_text(conf_text, encoding="utf-8")

        disp = ":99" if args.dry_run else (find_free_x_display() if use_x11 else None)
        env = build_clean_sdl_env(disp, host_env_extra, use_x11=use_x11)

        cmd: List[str] = [emu_bin or f"<{args.emu}>", "-conf", str(conf_path)]
        if args.emu == "dbx":
            cmd.extend(["-nopromptfolder", "-fastlaunch"])

        if args.dry_run:
            payload = {
                "emu": args.emu,
                "bin": cmd[0],
                "display_mode": display_mode,
                "sdl_videodriver": env["SDL_VIDEODRIVER"],
                "wayland_stripped": "WAYLAND_DISPLAY" not in env,
                "mount_c": str(mount_c),
                "cmd": cmd,
                "autoexec": autoexec_lines,
                "steps": steps,
                "conf": conf_text,
            }
            if args.json:
                print(json.dumps(payload, indent=2))
            else:
                print(f"[dry-run] emu={args.emu} mode={display_mode} SDL_VIDEODRIVER={env['SDL_VIDEODRIVER']} mount_c={mount_c}")
                print("CMD:", " ".join(repr(x) if " " in x else x for x in cmd))
                print("[autoexec]:")
                for line in autoexec_lines:
                    print(f"  {line}")
            return 0

        if use_x11 and disp:
            xvfb_proc = subprocess.Popen(
                ["Xvfb", disp, "-screen", "0", f"{args.screen}x24"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            time.sleep(0.4)

        db_proc = subprocess.Popen(
            cmd,
            env=env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )

        if steps:
            for st in steps:
                act = st["action"]
                if act == "wait":
                    time.sleep(st["seconds"])
                elif act == "wait-file":
                    deadline = time.monotonic() + st["timeout"]
                    while time.monotonic() < deadline:
                        if find_ci_rel_path(mount_c, st["path"]) is not None:
                            break
                        if db_proc.poll() is not None:
                            break
                        time.sleep(0.25)
                elif act == "key":
                    subprocess.run(
                        ["xdotool", "key", "--clearmodifiers", st["keysym"]],
                        env=env,
                        timeout=5,
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                elif act == "keys":
                    for k in st["keys"]:
                        subprocess.run(
                            ["xdotool", "key", "--clearmodifiers", k],
                            env=env,
                            timeout=5,
                            stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL,
                        )
                        time.sleep(st["delay"])
                elif act == "type":
                    subprocess.run(
                        ["xdotool", "type", "--clearmodifiers", st["text"]],
                        env=env,
                        timeout=5,
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                elif act == "move":
                    subprocess.run(
                        ["xdotool", "mousemove", str(st["x"]), str(st["y"])],
                        env=env,
                        timeout=5,
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                elif act == "click":
                    subprocess.run(
                        ["xdotool", "mousemove", str(st["x"]), str(st["y"]), "click", str(st["btn"])],
                        env=env,
                        timeout=5,
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                elif act == "shot":
                    shot_p = Path(st["out"])
                    _grab_x11_frame(disp or ":0", args.screen, shot_p, env)
                    shots.append(analyze_image(shot_p))
            db_proc.terminate()
            try:
                rc = db_proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                db_proc.kill()
                rc = db_proc.wait()
        else:
            try:
                rc = db_proc.wait(timeout=args.timeout)
            except subprocess.TimeoutExpired:
                timed_out = True
                db_proc.kill()
                rc = db_proc.wait()

        if args.json:
            print(json.dumps({"returncode": rc, "timed_out": timed_out, "shots": shots}, indent=2))
        else:
            print(f"dosbox-run finished: rc={rc} timed_out={timed_out}")
            for s in shots:
                bbox_s = (
                    f"{s['bbox'][0]},{s['bbox'][1]}..{s['bbox'][2]},{s['bbox'][3]} ({s['bbox_w']}x{s['bbox_h']})"
                    if s["bbox"]
                    else "ALL_BLACK"
                )
                bk = " ".join(f"{k}={v}" for k, v in s["buckets"].items() if v > 0)
                print(f"  shot {s['path']}: nonblack={s['nonblack_pct']}% bbox={bbox_s} {bk}")
        return 0 if not timed_out else 1
    finally:
        if db_proc and db_proc.poll() is None:
            db_proc.terminate()
            try:
                db_proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                db_proc.kill()
        if xvfb_proc and xvfb_proc.poll() is None:
            xvfb_proc.terminate()
            try:
                xvfb_proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                xvfb_proc.kill()
        if not args.keep_temp:
            shutil.rmtree(tmp_root, ignore_errors=True)


def parse_probe_bin(data: bytes) -> Dict[str, Any]:
    """Decode the 24-byte PROBE.BIN record emitted by PROBE_COM_HEX."""
    if len(data) < 22:
        raise ValueError(f"Expected >= 22 bytes in PROBE.BIN, got {len(data)}")
    flags, imr0, imr1, i8o, i8s, i1co, i1cs, dpmi, t0, t1 = struct.unpack_from(
        "<HBBHHHHHII", data, 0
    )
    return {
        "flags": f"0x{flags:04x}",
        "if_enabled": bool((flags >> 9) & 1),
        "pic_master_imr": f"0x{imr0:02x}",
        "irq0_masked": bool(imr0 & 1),
        "irq1_masked": bool((imr0 >> 1) & 1),
        "pic_slave_imr": f"0x{imr1:02x}",
        "ivt_08h": f"{i8s:04x}:{i8o:04x}",
        "ivt_1ch": f"{i1cs:04x}:{i1co:04x}",
        "dpmi_int2f_1687_ax": f"0x{dpmi:04x}",
        "dpmi_present": dpmi == 0,
        "ticks_before": t0,
        "ticks_after": t1,
        "ticks_delta": t1 - t0,
    }


def cmd_dosbox_probe(args: argparse.Namespace) -> int:
    conf_data = load_launcher_conf()
    emu_bin = discover_dosbox(args.emu, args.emu_bin, conf_data)
    if not emu_bin:
        print(f"Error: DOSBox binary for '{args.emu}' not found", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory(prefix="dos_diag_probe_") as tmp_s:
        tmp_root = Path(tmp_s)
        t_drive = tmp_root / "t_drive"
        t_drive.mkdir()
        (t_drive / "PROBE.COM").write_bytes(bytes.fromhex(PROBE_COM_HEX))

        mount_c: Optional[Path] = None
        if args.sandbox_copy:
            mount_c = tmp_root / "c_drive"
            shutil.copytree(Path(args.sandbox_copy), mount_c)
        elif args.mount_c:
            mount_c = Path(args.mount_c)
        else:
            mount_c = tmp_root / "c_drive"
            mount_c.mkdir()

        autoexec_lines: List[str] = [f'mount c "{mount_c}"', f'mount t "{t_drive}"']
        if args.cdimg:
            autoexec_lines.append(f'imgmount d "{args.cdimg}" -t iso')
        autoexec_lines.append("c:")
        for kv in args.dos_env or []:
            autoexec_lines.append(f"set {kv}")
        for c in args.cmd or []:
            norm_c = normalize_dos_command(c)
            if norm_c:
                autoexec_lines.append(norm_c)
        autoexec_lines.extend(["mem > T:\\PMEM.TXT", "set > T:\\PSET.TXT"])
        if args.hw_probe:
            autoexec_lines.extend(["t:", "PROBE.COM"])
        autoexec_lines.append("exit")

        conf_path = tmp_root / "probe.conf"
        conf_path.write_text(
            build_dosbox_conf(
                emu=args.emu,
                memsize=args.memsize,
                cycles=args.cycles,
                core=args.core,
                output="surface",
                glide=False,
                overrides=args.set or [],
                autoexec_lines=autoexec_lines,
            ),
            encoding="utf-8",
        )

        env = build_clean_sdl_env(None, {}, use_x11=False)
        cmd: List[str] = [emu_bin, "-conf", str(conf_path)]
        if args.emu == "dbx":
            cmd.extend(["-nopromptfolder", "-fastlaunch"])

        p = subprocess.run(
            cmd,
            env=env,
            timeout=args.timeout,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )

        mem_f = find_ci_rel_path(t_drive, "PMEM.TXT")
        set_f = find_ci_rel_path(t_drive, "PSET.TXT")
        bin_f = find_ci_rel_path(t_drive, "PROBE.BIN")
        mem_text = mem_f.read_text(encoding="utf-8", errors="replace").strip() if mem_f else ""
        set_text = set_f.read_text(encoding="utf-8", errors="replace").strip() if set_f else ""
        hw_info = parse_probe_bin(bin_f.read_bytes()) if bin_f else None

        if args.json:
            print(
                json.dumps(
                    {
                        "emu": args.emu,
                        "returncode": p.returncode,
                        "hw_probe": hw_info,
                        "env": set_text.splitlines(),
                        "mem": mem_text.splitlines(),
                    },
                    indent=2,
                )
            )
            return 0

        print(f"=== dosbox-probe ({args.emu}, rc={p.returncode}) ===")
        if hw_info:
            print(
                f"  HW Probe : FLAGS={hw_info['flags']} IF={int(hw_info['if_enabled'])} "
                f"PIC_IMR=({hw_info['pic_master_imr']},{hw_info['pic_slave_imr']}) "
                f"IRQ0_masked={int(hw_info['irq0_masked'])} DPMI={hw_info['dpmi_int2f_1687_ax']}"
            )
            print(
                f"  Vectors  : IVT08={hw_info['ivt_08h']} IVT1C={hw_info['ivt_1ch']} "
                f"ticks={hw_info['ticks_before']}->{hw_info['ticks_after']} (+{hw_info['ticks_delta']})"
            )
        if set_text:
            print("  DOS Env  :")
            for line in set_text.splitlines():
                if line.strip():
                    print(f"    {line.strip()}")
        if mem_text:
            print("  DOS MEM  :")
            for line in mem_text.splitlines():
                if line.strip():
                    print(f"    {line.rstrip()}")
    return 0


# ---------------------------------------------------------------------------
# CLI Argument Parser & Dispatch
# ---------------------------------------------------------------------------

def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="dos_diag.py",
        description="Reusable DOS/32 binary, optical disc, image, and headless DOSBox diagnostics.",
    )
    sub = parser.add_subparsers(dest="subcommand", required=True)

    # exe-info
    p_info = sub.add_parser("exe-info", help="Inspect MZ16 / LE / LX / PE32 binaries")
    p_info.add_argument("files", nargs="+", help="Binary file(s) to inspect")
    p_info.add_argument("--entropy", action="store_true", help="Compute per-16 KiB Shannon entropy")
    p_info.add_argument("--compare", action="store_true", help="Print cross-file comparison summary")
    p_info.add_argument("--full-hash", action="store_true", help="Print full 64-char SHA-256")
    p_info.add_argument("--json", action="store_true", help="Emit JSON output")

    # exe-strings
    p_str = sub.add_parser("exe-strings", help="Extract filtered/preset strings with file & VMA offsets")
    p_str.add_argument("file", help="Target executable/library")
    p_str.add_argument("--grep", default="", help="Regex filter pattern")
    p_str.add_argument("--preset", choices=sorted(STRING_PRESETS), help="Built-in domain regex preset")
    p_str.add_argument("--min-len", type=int, default=5, help="Minimum ASCII string length (default: 5)")
    p_str.add_argument("--limit", type=int, default=100, help="Maximum emitted lines (default: 100)")
    p_str.add_argument("--case-sensitive", action="store_true", help="Make --grep case-sensitive")
    p_str.add_argument("--json", action="store_true", help="Emit JSON output")

    # exe-disasm
    p_dis = sub.add_parser("exe-disasm", help="Targeted objdump disassembly of LE objects, PE sections, or MZ16")
    p_dis.add_argument("file", help="Target executable")
    p_dis.add_argument("--object", type=int, default=1, help="1-based LE/LX object index (default: 1)")
    p_dis.add_argument("--section", default="", help="PE section name (default: .text)")
    p_dis.add_argument("--mode", type=int, choices=[16, 32], default=None, help="Force 16-bit or 32-bit x86 disassembly")
    p_dis.add_argument("--range", default="", help="Address window 0xSTART:0xEND")
    p_dis.add_argument("--grep", default="", help="Regex filter with context lines")
    p_dis.add_argument("--preset", choices=sorted(DISASM_PRESETS), help="Built-in opcode/port/int filter preset")
    p_dis.add_argument("--callers", default="", help="Find call/jump sites targeting 0xADDR")
    p_dis.add_argument("--context", "-C", type=int, default=5, help="Context lines around matches (default: 5)")
    p_dis.add_argument("--limit", type=int, default=200, help="Maximum emitted lines (default: 200)")
    p_dis.add_argument("--raw-out", default="", help="Save full unfiltered disassembly to file")

    # disc
    p_disc = sub.add_parser("disc", help="Read-only ISO-9660 / CUE+BIN / MDF+MDS inspector & extractor")
    disc_sub = p_disc.add_subparsers(dest="action", required=True)

    for act in ("info", "ls", "cat", "extract"):
        sp = disc_sub.add_parser(act)
        sp.add_argument("image", help="Path to .iso, .cue, .bin, .mds, or .mdf")
        sp.add_argument("--no-joliet", action="store_true", help="Force primary 8.3 PVD directory tree")
        if act == "ls":
            sp.add_argument("subpath", nargs="?", default="", help="Optional subdirectory on disc")
            sp.add_argument("--recursive", "-r", action="store_true", help="Recurse into subdirectories")
            sp.add_argument("--glob", default="", help="Filter filenames/paths with wildcard")
            sp.add_argument("--json", action="store_true")
        elif act == "cat":
            sp.add_argument("target", help="File path inside disc")
            sp.add_argument("--max-bytes", type=int, default=65536, help="Max bytes to print")
        elif act == "extract":
            sp.add_argument("target", help="File, directory, or glob inside disc")
            sp.add_argument("--out", required=True, help="Output host directory")
            sp.add_argument("--flat", action="store_true", help="Write files flat without subdirectories")
            sp.add_argument("--via-dosbox", action="store_true", help="Use headless DOSBox imgmount fallback")
            sp.add_argument("--emu", choices=["svn", "dbx", "staging"], default="svn")
            sp.add_argument("--json", action="store_true")
        else:
            sp.add_argument("--json", action="store_true")

    # img-analyze
    p_img = sub.add_parser("img-analyze", help="Analyze PNG/PPM image bounds, non-black ratio, solid/blank & color buckets")
    p_img.add_argument("images", nargs="+", help="PNG or P6 PPM image file(s)")
    p_img.add_argument("--bucket", action="append", help="Custom bucket NAME=r0-r1,g0-g1,b0-b1")
    p_img.add_argument("--black-thresh", type=int, default=8, help="Channel max for black pixel detection (default: 8)")
    p_img.add_argument("--diff", action="store_true", help="Compare subsequent images against the first image")
    p_img.add_argument("--json", action="store_true")

    # dosbox-run
    p_run = sub.add_parser("dosbox-run", help="Wayland-safe headless DOSBox runner (dummy/Xvfb) + input/capture steps")
    p_run.add_argument("--emu", choices=["svn", "dbx", "staging"], default="svn")
    p_run.add_argument("--emu-bin", default="", help="Explicit DOSBox binary path")
    p_run.add_argument("--mount-c", default="", help="Directory to mount directly as C:")
    p_run.add_argument("--sandbox-copy", default="", help="Copy directory to temp sandbox C: (never mutates source)")
    p_run.add_argument("--sandbox-include", action="append", help="Relative file/dir to copy when using --sandbox-copy")
    p_run.add_argument("--cdimg", default="", help="ISO/CUE image to imgmount as D:")
    p_run.add_argument("--ovl-dir", default="", help="Directory to mount as V: and append to PATH")
    p_run.add_argument("--memsize", type=int, default=32)
    p_run.add_argument("--cycles", default="max")
    p_run.add_argument("--core", default="auto")
    p_run.add_argument("--output", default="surface")
    p_run.add_argument("--glide", choices=["true", "false"], default="false")
    p_run.add_argument("--set", action="append", help="Override DOSBox INI key: section.key=value")
    p_run.add_argument("--dos-env", action="append", help="DOS environment var: KEY=VAL")
    p_run.add_argument("--env", action="append", help="Host environment var: KEY=VAL")
    p_run.add_argument("--start-drive", choices=["c:", "d:"], default="c:")
    p_run.add_argument("--cmd", action="append", help="DOS command added to [autoexec] (repeatable; auto-calls .bat)")
    p_run.add_argument("--exit", action="store_true", help="Append exit to [autoexec] after commands")
    p_run.add_argument("--display-mode", choices=["auto", "xvfb", "dummy"], default="auto")
    p_run.add_argument("--screen", default="800x600", help="Xvfb geometry WxH (default: 800x600)")
    p_run.add_argument("--step", action="append", help="Automation step: wait:S, wait-file:P[:T], key:K, keys:K1,K2[:D], type:T, move:X,Y, click:X,Y[:B], shot:FILE")
    p_run.add_argument("--steps-file", default="", help="File containing one --step spec per line")
    p_run.add_argument("--timeout", type=float, default=30.0)
    p_run.add_argument("--keep-temp", action="store_true")
    p_run.add_argument("--dry-run", action="store_true")
    p_run.add_argument("--json", action="store_true")

    # dosbox-probe
    p_prb = sub.add_parser("dosbox-probe", help="Non-interactive dummy-display DOS MEM / env / interrupt / PIT runtime probe")
    p_prb.add_argument("--emu", choices=["svn", "dbx", "staging"], default="svn")
    p_prb.add_argument("--emu-bin", default="")
    p_prb.add_argument("--mount-c", default="", help="Directory to mount read/use as C: (outputs stay on isolated T:)")
    p_prb.add_argument("--sandbox-copy", default="")
    p_prb.add_argument("--cdimg", default="")
    p_prb.add_argument("--memsize", type=int, default=32)
    p_prb.add_argument("--cycles", default="max")
    p_prb.add_argument("--core", default="auto")
    p_prb.add_argument("--set", action="append", help="Override DOSBox INI key: section.key=value")
    p_prb.add_argument("--dos-env", action="append", help="DOS environment var: KEY=VAL")
    p_prb.add_argument("--cmd", action="append", help="DOS command added to [autoexec] before collecting MEM/SET/PROBE")
    p_prb.add_argument("--hw-probe", action="store_true", help="Run embedded 16-bit PROBE.COM to inspect FLAGS, PIC IMR, IVT 08/1C, DPMI & ticks")
    p_prb.add_argument("--timeout", type=float, default=15.0)
    p_prb.add_argument("--json", action="store_true")

    return parser


SUBCOMMANDS = {
    "exe-info": cmd_exe_info,
    "exe-strings": cmd_exe_strings,
    "exe-disasm": cmd_exe_disasm,
    "disc": cmd_disc,
    "img-analyze": cmd_img_analyze,
    "dosbox-run": cmd_dosbox_run,
    "dosbox-probe": cmd_dosbox_probe,
}


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    return SUBCOMMANDS[args.subcommand](args)


if __name__ == "__main__":
    sys.exit(main())
