#!/usr/bin/env python3
"""
run_conformance_matrix.py - Multi-wrapper / multi-emulator Glide conformance runner.

SPDX-License-Identifier: GPL-3.0-or-later

Runs the clean-room C99 `glide_conformance` binaries across glide-ng backends
(Vulkan, OpenGL ES, Software), DOSBox-X / DOSBox-Staging SW Voodoo (with an
authentic 3dfx SST-1 OVL), DOSBox-SVN + OpenGLide, and Win32/Wine wrappers
(nGlide, dgVoodoo2, glide-ng Win32) with strict per-target process-group
timeout watchdogs, then emits a side-by-side Markdown & JSON conformance matrix.
"""

import argparse
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path


def parse_shell_conf(path: Path) -> dict:
    """Parse simple KEY="VALUE" lines from launcher .conf files."""
    out = {}
    if not path.is_file():
        return out
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        s = line.strip()
        if not s or s.startswith("#") or "=" not in s:
            continue
        k, v = s.split("=", 1)
        k = k.strip()
        v = v.strip().strip('"').strip("'")
        out[k] = os.path.expanduser(v)
    return out


def run_with_watchdog(cmd, cwd, env, timeout_s):
    """Run cmd in its own process group with a hard SIGKILL timeout watchdog."""
    t0 = time.monotonic()
    log_path = Path(cwd) / "_runner_stdout.log"
    with log_path.open("wb") as out_f:
        proc = subprocess.Popen(
            cmd,
            cwd=str(cwd),
            env=env,
            stdout=out_f,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )
        timed_out = False
        try:
            rc = proc.wait(timeout=timeout_s)
        except subprocess.TimeoutExpired:
            timed_out = True
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            try:
                rc = proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                rc = -9
        elapsed = time.monotonic() - t0
    raw_out = log_path.read_text(encoding="utf-8", errors="replace") if log_path.is_file() else ""
    return rc, timed_out, elapsed, raw_out


def extract_last_test_from_stdout(text: str) -> str:
    matches = re.findall(r"\[(?:PASS|FAIL|WARN|SKIP|BLOCKED)\s*\]\s+(\S+)", text)
    return matches[-1] if matches else ""


def write_blocklist_file(path: Path, blocklist: dict) -> None:
    lines = [f"{tid}: {reason}" for tid, reason in blocklist.items()]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def run_linux_target(name: str, binary: Path, extra_env: dict, timeout_s: int,
                     headless_gng: bool = True, blocklist: dict = None) -> dict:
    with tempfile.TemporaryDirectory(prefix=f"gconf_{name}_") as td:
        td_path = Path(td)
        json_out = td_path / "report.json"
        env = os.environ.copy()
        if headless_gng:
            env["GLIDE_NG_HEADLESS"] = "1"
        env.update(extra_env)
        cmd = [str(binary), f"--json={json_out}"]
        if blocklist:
            bl_path = td_path / "blocklist.txt"
            write_blocklist_file(bl_path, blocklist)
            cmd.append(f"--blocklist={bl_path}")
        rc, timed_out, elapsed, raw_out = run_with_watchdog(cmd, td_path, env, timeout_s)
        return finalize_target_result(name, json_out, rc, timed_out, elapsed, raw_out)


def run_dosbox_target(name: str, dos_exe: Path, ovl_path: Path, dosbox_bin: str,
                      conf_body: str, extra_args: list, extra_env: dict,
                      timeout_s: int, blocklist: dict = None) -> dict:
    with tempfile.TemporaryDirectory(prefix=f"gconf_{name}_") as td:
        td_path = Path(td)
        shutil.copy2(dos_exe, td_path / "GCONFORM.EXE")
        shutil.copy2(ovl_path, td_path / "GLIDE2X.OVL")
        if blocklist:
            write_blocklist_file(td_path / "BLIST.TXT", blocklist)
            conf_body = conf_body.replace(
                "GCONFORM.EXE --json=OUT.JSN",
                "GCONFORM.EXE --blocklist=BLIST.TXT --json=OUT.JSN",
            )
        conf_path = td_path / "run.conf"
        conf_path.write_text(conf_body, encoding="utf-8")

        env = os.environ.copy()
        env.update(extra_env)
        cmd = [dosbox_bin, "-conf", str(conf_path)] + extra_args
        rc, timed_out, elapsed, raw_out = run_with_watchdog(cmd, td_path, env, timeout_s)

        txt_out = td_path / "OUT.TXT"
        if txt_out.is_file():
            raw_out = txt_out.read_text(encoding="utf-8", errors="replace")
        json_out = td_path / "OUT.JSN"
        return finalize_target_result(name, json_out, rc, timed_out, elapsed, raw_out)


def merge_winedll_overrides(base_val: str, extra: str) -> str:
    parts = [p.strip() for p in base_val.split(";") if p.strip()]
    existing_keys = {p.split("=", 1)[0].strip().lower() for p in parts if "=" in p}
    for item in extra.split(";"):
        item = item.strip()
        if not item or "=" not in item:
            continue
        k = item.split("=", 1)[0].strip().lower()
        if k not in existing_keys:
            parts.append(item)
            existing_keys.add(k)
    return ";".join(parts)


def run_wine_staged(name: str, win_exe: Path, td_path: Path,
                    extra_conf: dict, extra_env: dict, timeout_s: int,
                    extra_cli: list = None, blocklist: dict = None) -> dict:
    for fname, content in extra_conf.items():
        (td_path / fname).write_text(content, encoding="utf-8")

    json_out = td_path / "out.json"
    env = os.environ.copy()
    env["WINEDEBUG"] = "-all"
    env["DXVK_LOG_LEVEL"] = "none"
    env.update(extra_env)
    env["WINEDLLOVERRIDES"] = merge_winedll_overrides(
        env.get("WINEDLLOVERRIDES", ""), "winedbg.exe=d"
    )
    cmd = ["wine", win_exe.name, "--json=out.json"]
    if extra_cli:
        cmd.extend(extra_cli)
    if blocklist:
        write_blocklist_file(td_path / "blocklist.txt", blocklist)
        cmd.append("--blocklist=blocklist.txt")
    rc, timed_out, elapsed, raw_out = run_with_watchdog(cmd, td_path, env, timeout_s)
    return finalize_target_result(name, json_out, rc, timed_out, elapsed, raw_out)


def run_wine_target(name: str, win_exe: Path, dll_dir: Path,
                    extra_conf: dict, extra_env: dict, timeout_s: int,
                    extra_cli: list = None, blocklist: dict = None) -> dict:
    with tempfile.TemporaryDirectory(prefix=f"gconf_{name}_") as td:
        td_path = Path(td)
        shutil.copy2(win_exe, td_path / win_exe.name)
        for dll in dll_dir.glob("*.[dD][lL][lL]"):
            shutil.copy2(dll, td_path / dll.name.lower())
        return run_wine_staged(name, win_exe, td_path, extra_conf, extra_env,
                               timeout_s, extra_cli=extra_cli, blocklist=blocklist)


def run_wine_split_target(name: str, win_exe: Path, dll_dir: Path,
                          suite_groups: list, extra_conf: dict,
                          extra_env: dict, timeout_s: int) -> dict:
    """Run suites across separate Wine processes and merge results (for wrappers
    that suffer internal state corruption across large combined runs)."""
    merged = None
    seen = set()
    total_wall = 0.0
    for grp in suite_groups:
        res = run_wine_target(name, win_exe, dll_dir, extra_conf, extra_env,
                              timeout_s, extra_cli=[f"--suite={grp}"])
        total_wall += res.get("wall_s", 0.0)
        if res["run_status"] != "OK":
            res["wall_s"] = round(total_wall, 2)
            return res
        if merged is None:
            merged = dict(res)
            merged["tests"] = []
        for t in res.get("tests", []):
            if t["id"] not in seen:
                seen.add(t["id"])
                merged["tests"].append(t)
    if merged is None:
        return finalize_target_result(name, Path("/nonexistent"), 1, False, total_wall, "")
    tests = merged["tests"]
    n_pass = sum(1 for t in tests if t["status"] == "PASS")
    n_warn = sum(1 for t in tests if t["status"] == "WARN")
    n_fail = sum(1 for t in tests if t["status"] == "FAIL")
    n_skip = sum(1 for t in tests if t["status"] == "SKIP")
    n_blk  = sum(1 for t in tests if t["status"] == "BLOCKED")
    appl = n_pass + n_warn + n_fail + n_blk
    pct = (100.0 * (n_pass + 0.5 * n_warn) / appl) if appl > 0 else 0.0
    merged["wall_s"] = round(total_wall, 2)
    merged["summary"] = {
        "total": len(tests), "pass": n_pass, "warn": n_warn,
        "fail": n_fail, "skip": n_skip, "blocked": n_blk,
        "conformance_pct": round(pct, 2),
    }
    return merged


def run_wine_zip_target(name: str, win_exe: Path, zip_path: Path, zip_entries: dict,
                        extra_conf: dict, extra_env: dict, timeout_s: int) -> dict:
    with tempfile.TemporaryDirectory(prefix=f"gconf_{name}_") as td:
        td_path = Path(td)
        shutil.copy2(win_exe, td_path / win_exe.name)
        with zipfile.ZipFile(zip_path, "r") as zf:
            for member, dst_name in zip_entries.items():
                data = zf.read(member)
                (td_path / dst_name).write_bytes(data)
        return run_wine_staged(name, win_exe, td_path, extra_conf, extra_env, timeout_s)


def finalize_target_result(name: str, json_path: Path, rc: int, timed_out: bool,
                           elapsed: float, raw_out: str) -> dict:
    if json_path.is_file():
        try:
            data = json.loads(json_path.read_text(encoding="utf-8", errors="replace"))
            data["target"] = name
            data["run_status"] = "OK"
            data["wall_s"] = round(elapsed, 2)
            return data
        except json.JSONDecodeError:
            pass

    last_test = extract_last_test_from_stdout(raw_out)
    status = "TIMEOUT" if timed_out else f"CRASH(rc={rc})"
    return {
        "target": name,
        "run_status": status,
        "wall_s": round(elapsed, 2),
        "version": "",
        "hardware": "",
        "last_completed_test": last_test,
        "summary": {
            "total": 0, "pass": 0, "warn": 0, "fail": 0,
            "skip": 0, "blocked": 0, "conformance_pct": 0.0
        },
        "tests": [],
    }


def render_markdown(reports: list) -> str:
    lines = ["# 3dfx Glide Multi-Wrapper Conformance Matrix", ""]
    lines.append("## Summary")
    lines.append("")
    lines.append("| Target | Run Status | Version | Hardware | PASS | WARN | FAIL | SKIP | Score | Time |")
    lines.append("| :--- | :---: | :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: |")
    for r in reports:
        s = r.get("summary", {})
        ver = r.get("version", "") or "-"
        hw = r.get("hardware", "") or "-"
        score = f"**{s.get('conformance_pct', 0.0):.1f}%**" if r["run_status"] == "OK" else "-"
        lines.append(
            f"| `{r['target']}` | {r['run_status']} | `{ver}` | {hw} | "
            f"{s.get('pass', 0)} | {s.get('warn', 0)} | {s.get('fail', 0)} | "
            f"{s.get('skip', 0)} | {score} | {r.get('wall_s', 0.0):.1f}s |"
        )

    # Collect union of all test IDs in order
    all_ids = []
    seen = set()
    for r in reports:
        for t in r.get("tests", []):
            if t["id"] not in seen:
                seen.add(t["id"])
                all_ids.append(t["id"])

    if all_ids:
        lines.append("")
        lines.append("## Per-Test Comparison")
        lines.append("")
        ok_reports = [r for r in reports if r["run_status"] == "OK"]
        header = "| Test ID | " + " | ".join(f"`{r['target']}`" for r in ok_reports) + " |"
        sep = "| :--- | " + " | ".join(":---:" for _ in ok_reports) + " |"
        lines.append(header)
        lines.append(sep)
        maps = [{t["id"]: t["status"] for t in r.get("tests", [])} for r in ok_reports]
        for tid in all_ids:
            cells = []
            for m in maps:
                st = m.get(tid, "-")
                if st == "PASS":
                    cells.append("PASS")
                elif st == "FAIL":
                    cells.append("**FAIL**")
                elif st == "WARN":
                    cells.append("WARN")
                elif st == "SKIP":
                    cells.append("skip")
                else:
                    cells.append(st)
            lines.append(f"| `{tid}` | " + " | ".join(cells) + " |")

        # Discrepancy section (includes crashed / timed-out targets)
        lines.append("")
        lines.append("## Failures & Discrepancies")
        lines.append("")
        any_disc = False
        for r in reports:
            if r["run_status"] != "OK":
                any_disc = True
                last_t = r.get("last_completed_test", "")
                tail = f" (last completed: `{last_t}`)" if last_t else " (before first completed test)"
                lines.append(f"### `{r['target']}`")
                lines.append(f"- **{r['run_status']}**{tail}")
                lines.append("")
                continue
            fails = [t for t in r.get("tests", []) if t["status"] in ("FAIL", "WARN", "BLOCKED")]
            if fails:
                any_disc = True
                lines.append(f"### `{r['target']}` (`{r.get('version', '')}`)")
                for t in fails:
                    obs = t.get("observed") or t.get("detail", "")
                    exp = t.get("expected", "")
                    src = t.get("source_of_truth", "")
                    lines.append(f"- **{t['status']}** `{t['id']}` — **Observed:** {obs}")
                    if exp:
                        lines.append(f"  - *Expected:* {exp}")
                    if src:
                        lines.append(f"  - *Source:* {src}")
                lines.append("")
        if not any_disc:
            lines.append("All targets passed every applicable test with zero discrepancies.")

    return "\n".join(lines) + "\n"


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    xdg_conf = Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config")) / "glide-ng"
    db_conf = parse_shell_conf(xdg_conf / "dosbox-launcher.conf")
    wine_conf = parse_shell_conf(xdg_conf / "wine-launcher.conf")

    ap = argparse.ArgumentParser(description="Run Glide conformance matrix across wrappers & emulators.")
    ap.add_argument("--build-dir", default=str(repo_root / "build_release"),
                    help="CMake build directory containing bin/, win32/bin/, dos/")
    ap.add_argument("--targets", default="all",
                    help="Comma-separated target names or 'all'")
    ap.add_argument("--timeout", type=int, default=35,
                    help="Per-target watchdog timeout in seconds (default: 35)")
    ap.add_argument("--ovl-sst1", default=str(repo_root / "vendor/OVLs/242-sst1/GLIDE2X.OVL"),
                    help="Path to authentic 3dfx SST-1 GLIDE2X.OVL for DOSBox-X/Staging")
    ap.add_argument("--ovl-pass", default=str(repo_root / "vendor/OVLs/PASS/glide2x.ovl"),
                    help="Path to HLE passthrough GLIDE2X.OVL for DOSBox-SVN")
    ap.add_argument("--nglide-dir", default=wine_conf.get("NGLIDE_DIR", ""),
                    help="Directory containing nGlide glide2x.dll / glide3x.dll")
    ap.add_argument("--dgvoodoo-dir", default=wine_conf.get("DGVOODOO_DIR", ""),
                    help="Directory containing dgVoodoo2 glide2x.dll / glide3x.dll")
    ap.add_argument("--dgvoodoo263-zip", default=wine_conf.get("DGVOODOO_263_ZIP", ""),
                    help="Path to dgVoodoo2_63.zip (Wine-compatible 2.6x baseline)")
    ap.add_argument("--dgvoodoo245-zip", default=wine_conf.get("DGVOODOO_245_ZIP", ""),
                    help="Path to dgVoodoo2_45.zip (older 2.4x baseline)")
    ap.add_argument("--openglide-lib", default=db_conf.get("OG_LIBS", ""),
                    help="Directory containing OpenGLide libglide2x.so")
    ap.add_argument("--openglide-ng-lib", default="",
                    help="Directory containing openglide-ng libglide2x.so")
    ap.add_argument("--dgvoodoo-extra", action="append", default=[],
                    help="Extra Wine dgVoodoo2 target as LABEL=DIR (repeatable)")
    ap.add_argument("--out-md", default="", help="Write Markdown matrix report to path")
    ap.add_argument("--out-json", default="", help="Write combined JSON report to path")
    args = ap.parse_args()

    build_dir = Path(args.build_dir)
    g2_linux = build_dir / "bin/glide2_conformance"
    g3_linux = build_dir / "bin/glide3_conformance"
    g2_dos = build_dir / "dos/glide_conformance.exe"
    g2_win = build_dir / "win32/bin/glide2_conformance.exe"
    g3_win = build_dir / "win32/bin/glide3_conformance.exe"
    gng_win_dir = build_dir / "win32/bin"

    selected = set(t.strip() for t in args.targets.split(",")) if args.targets != "all" else None

    def want(name: str) -> bool:
        return selected is None or name in selected

    reports = []

    # 1. Native Linux glide-ng backends
    if g2_linux.is_file():
        for b in ("vulkan", "opengl_es", "software"):
            tname = f"gng-g2-{b}"
            if want(tname):
                print(f"Running {tname} ...", flush=True)
                reports.append(run_linux_target(tname, g2_linux, {"GLIDE_NG_BACKEND": b}, args.timeout))

    if g3_linux.is_file():
        for b in ("vulkan", "opengl_es", "software"):
            tname = f"gng-g3-v5-{b}"
            if want(tname):
                print(f"Running {tname} ...", flush=True)
                reports.append(run_linux_target(
                    tname, g3_linux,
                    {"GLIDE_NG_BACKEND": b, "GLIDE_NG_CARD_MODEL": "Voodoo5"},
                    args.timeout,
                ))

    # 2. DOSBox-X SW Voodoo (authentic 3dfx 2.42-sst1 OVL)
    dosbox_x = db_conf.get("DOSBOX_X") or shutil.which("dosbox-x") or ""
    ovl_sst1 = Path(args.ovl_sst1)
    if want("dosbox-x-sw") and g2_dos.is_file() and ovl_sst1.is_file() and dosbox_x and Path(dosbox_x).is_file():
        print("Running dosbox-x-sw ...", flush=True)
        conf = (
            "[sdl]\noutput=surface\n[dosbox]\nmemsize=32\n"
            "[cpu]\ncore=dynamic\ncycles=max\n"
            "[voodoo]\nvoodoo_card=software\nglide=false\n"
            "[autoexec]\nmount c .\nc:\nGCONFORM.EXE --json=OUT.JSN > OUT.TXT\nexit\n"
        )
        reports.append(run_dosbox_target(
            "dosbox-x-sw", g2_dos, ovl_sst1, dosbox_x, conf,
            ["-nopromptfolder", "-silent"], {"SDL_VIDEODRIVER": "dummy"}, args.timeout,
        ))

    # 3. DOSBox-Staging SW Voodoo (authentic 3dfx 2.42-sst1 OVL)
    dosbox_stg = db_conf.get("DOSBOX_STAGING") or shutil.which("dosbox-staging") or ""
    if want("dosbox-staging-sw") and g2_dos.is_file() and ovl_sst1.is_file() and dosbox_stg and Path(dosbox_stg).is_file():
        print("Running dosbox-staging-sw ...", flush=True)
        conf = (
            "[sdl]\noutput=surface\n[dosbox]\nmemsize=32\n"
            "[cpu]\ncore=dynamic\ncycles=max\n"
            "[voodoo]\nvoodoo=true\n"
            "[autoexec]\nmount c .\nc:\nGCONFORM.EXE --json=OUT.JSN > OUT.TXT\nexit\n"
        )
        reports.append(run_dosbox_target(
            "dosbox-staging-sw", g2_dos, ovl_sst1, dosbox_stg, conf,
            [], {"SDL_VIDEODRIVER": "dummy"}, args.timeout,
        ))

    # 4. Native Linux OpenGLide & DOSBox-SVN + OpenGLide
    dosbox_svn = db_conf.get("DOSBOX_SVN", "")
    og_lib = Path(args.openglide_lib) if args.openglide_lib else Path("/nonexistent")
    if og_lib.is_dir():
        if want("openglide-g2") and g2_linux.is_file() and (
            (og_lib / "libglide2x.so").is_file() or (og_lib / "libglide2x.so.0").is_file()
        ):
            print("Running openglide-g2 ...", flush=True)
            reports.append(run_linux_target(
                "openglide-g2", g2_linux, {"LD_LIBRARY_PATH": str(og_lib)},
                args.timeout, headless_gng=False,
            ))
        if want("openglide-g3") and g3_linux.is_file() and (
            (og_lib / "libglide3x.so").is_file() or (og_lib / "libglide3x.so.0").is_file()
        ):
            print("Running openglide-g3 ...", flush=True)
            # OpenGLide exports 19 Glide 3.x entry points under wrap3x_* while
            # leaving Glide 2.x arities on the canonical gr* symbols, which
            # crashes on 64-bit / mismatched-arity calls. Mark those tests FAIL
            # via --blocklist so the rest of the 85-test suite completes.
            og_g3_reason = "OpenGLide libglide3x.so exports wrap3x_* instead of canonical Glide 3.x ABI arity"
            og_g3_blocklist = {
                tid: og_g3_reason for tid in (
                    "lfb.write_read_region",
                    "lfb.write_region_neg_stride",
                    "lfb.front_buffer_rw",
                    "tex.remaining_formats",
                    "tex.paletted_and_swap",
                    "tex.table_partial_update",
                    "tex.ncc_yiq",
                    "tex.ncc_table_select",
                    "tex.3df_loader",
                )
            }
            reports.append(run_linux_target(
                "openglide-g3", g3_linux, {"LD_LIBRARY_PATH": str(og_lib)},
                args.timeout, headless_gng=False, blocklist=og_g3_blocklist,
            ))

    og_ng_lib = Path(args.openglide_ng_lib) if args.openglide_ng_lib else Path("/nonexistent")
    if og_ng_lib.is_dir():
        if want("openglide-ng-g2") and g2_linux.is_file() and (
            (og_ng_lib / "libglide2x.so").is_file() or (og_ng_lib / "libglide2x.so.0").is_file()
        ):
            print("Running openglide-ng-g2 ...", flush=True)
            og_ng_env = {"LD_LIBRARY_PATH": str(og_ng_lib)}
            for sdl2_cand in ("/usr/lib/libSDL2-2.0.so.0", "/usr/lib64/libSDL2-2.0.so.0", "/usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0"):
                if Path(sdl2_cand).is_file():
                    og_ng_env["LD_PRELOAD"] = sdl2_cand
                    break
            # openglide-ng segfaults on any second grSstWinOpen in the same process.
            og_ng_reopen_reason = "openglide-ng segfaults on second grSstWinOpen in same process"
            reports.append(run_linux_target(
                "openglide-ng-g2", g2_linux, og_ng_env,
                args.timeout, headless_gng=False,
                blocklist={
                    "state.win_reopen": og_ng_reopen_reason,
                    "colorfmt.abgr_rgba_bgra": og_ng_reopen_reason,
                    "lfb.origin_lower_left": og_ng_reopen_reason,
                },
            ))

    ovl_pass = Path(args.ovl_pass)
    if want("dosbox-svn-openglide") and g2_dos.is_file() and ovl_pass.is_file() and dosbox_svn and Path(dosbox_svn).is_file() and og_lib.is_dir():
        print("Running dosbox-svn-openglide ...", flush=True)
        conf = (
            "[sdl]\noutput=surface\n[dosbox]\nmemsize=32\n"
            "[cpu]\ncore=dynamic\ncycles=max\n"
            "[glide]\nglide=true\nlfb=full_noaux\nsplash=false\n"
            "[autoexec]\nmount c .\nc:\nGCONFORM.EXE --json=OUT.JSN > OUT.TXT\nexit\n"
        )
        # DOSBox-SVN HLE glide.cpp lacks guTexGetMipMapInfo (CauseWay error 09).
        db_hle_reason = "DOSBox HLE glide.cpp lacks guTexGetMipMapInfo (CauseWay error 09)"
        reports.append(run_dosbox_target(
            "dosbox-svn-openglide", g2_dos, ovl_pass, dosbox_svn, conf,
            [], {"LD_LIBRARY_PATH": str(og_lib)}, args.timeout,
            blocklist={
                "gu.tex_allocator": db_hle_reason,
                "gu.tex_attr_endian_fb": db_hle_reason,
            },
        ))

    # 5. Win32 / Wine targets
    if shutil.which("wine"):
        if want("wine-gng-g2-sw") and g2_win.is_file() and (gng_win_dir / "glide2x.dll").is_file():
            print("Running wine-gng-g2-sw ...", flush=True)
            reports.append(run_wine_target(
                "wine-gng-g2-sw", g2_win, gng_win_dir, {},
                {"GLIDE_NG_HEADLESS": "1", "GLIDE_NG_BACKEND": "software"}, args.timeout,
            ))

        nglide_dir = Path(args.nglide_dir) if args.nglide_dir else Path("/nonexistent")
        if want("wine-nglide-g2") and g2_win.is_file() and nglide_dir.is_dir():
            print("Running wine-nglide-g2 ...", flush=True)
            reports.append(run_wine_target(
                "wine-nglide-g2", g2_win, nglide_dir, {}, {}, args.timeout,
            ))
        if want("wine-nglide-g3") and g3_win.is_file() and nglide_dir.is_dir():
            print("Running wine-nglide-g3 ...", flush=True)
            # Split non-ext and ext across two Wine processes to avoid nGlide's
            # internal heap corruption when tex + VSA-100 ext run in one process.
            reports.append(run_wine_split_target(
                "wine-nglide-g3", g3_win, nglide_dir,
                ["abi,state,gu,raster,depth,alpha,combine,fog,lfb,tex", "ext"],
                {}, {}, args.timeout,
            ))

        dgv_conf_v2 = (
            "Version = 0x263\n"
            "[General]\nFullScreenMode = false\n"
            "[Glide]\nVideoCard = voodoo_2\nOnboardRAM = 8\nMemorySizeOfTMU = 4096\n"
            "NumberOfTMUs = 2\nForceVerticalSync = false\n"
            "3DfxWatermark = false\n3DfxSplashScreen = false\n"
            "[DirectX]\ndgVoodooWatermark = false\n"
        )
        dgv_conf_napalm = (
            "Version = 0x263\n"
            "[General]\nFullScreenMode = false\n"
            "[Glide]\nVideoCard = other_greater\nOnboardRAM = 16\nMemorySizeOfTMU = 8192\n"
            "NumberOfTMUs = 2\nForceVerticalSync = false\n"
            "3DfxWatermark = false\n3DfxSplashScreen = false\n"
            "[DirectX]\ndgVoodooWatermark = false\n"
        )

        dgv263_zip = Path(args.dgvoodoo263_zip) if args.dgvoodoo263_zip else Path("/nonexistent")
        if dgv263_zip.is_file():
            if want("wine-dgvoodoo263-g2") and g2_win.is_file():
                print("Running wine-dgvoodoo263-g2 ...", flush=True)
                reports.append(run_wine_zip_target(
                    "wine-dgvoodoo263-g2", g2_win, dgv263_zip,
                    {"3Dfx/x86/Glide2x.dll": "glide2x.dll"},
                    {"dgVoodoo.conf": dgv_conf_v2}, {}, args.timeout,
                ))
            if want("wine-dgvoodoo263-g3") and g3_win.is_file():
                print("Running wine-dgvoodoo263-g3 ...", flush=True)
                reports.append(run_wine_zip_target(
                    "wine-dgvoodoo263-g3", g3_win, dgv263_zip,
                    {"3Dfx/x86/Glide3x.dll": "glide3x.dll"},
                    {"dgVoodoo.conf": dgv_conf_v2}, {}, args.timeout,
                ))
            if want("wine-dgvoodoo263-napalm") and g3_win.is_file():
                print("Running wine-dgvoodoo263-napalm ...", flush=True)
                reports.append(run_wine_zip_target(
                    "wine-dgvoodoo263-napalm", g3_win, dgv263_zip,
                    {"3Dfx/x86/Napalm/Glide3x.dll": "glide3x.dll"},
                    {"dgVoodoo.conf": dgv_conf_napalm}, {}, args.timeout,
                ))

        dgv245_zip = Path(args.dgvoodoo245_zip) if args.dgvoodoo245_zip else Path("/nonexistent")
        if dgv245_zip.is_file():
            if want("wine-dgvoodoo245-g2") and g2_win.is_file():
                print("Running wine-dgvoodoo245-g2 ...", flush=True)
                reports.append(run_wine_zip_target(
                    "wine-dgvoodoo245-g2", g2_win, dgv245_zip,
                    {"3Dfx/Glide2x.dll": "glide2x.dll"},
                    {}, {}, args.timeout,
                ))
            if want("wine-dgvoodoo245-g3") and g3_win.is_file():
                print("Running wine-dgvoodoo245-g3 ...", flush=True)
                reports.append(run_wine_zip_target(
                    "wine-dgvoodoo245-g3", g3_win, dgv245_zip,
                    {"3Dfx/Glide3x.dll": "glide3x.dll"},
                    {}, {}, args.timeout,
                ))

        for spec in args.dgvoodoo_extra:
            if "=" not in spec:
                print(f"Warning: ignoring invalid --dgvoodoo-extra '{spec}' (expected LABEL=DIR)", file=sys.stderr)
                continue
            label, raw_dir = spec.split("=", 1)
            label = label.strip()
            base_dir = Path(os.path.expanduser(raw_dir.strip()))
            if not label or not base_dir.is_dir():
                continue
            dll_dir = (base_dir / "x32") if (base_dir / "x32").is_dir() else base_dir
            dll_names = {p.name.lower() for p in dll_dir.glob("*.[dD][lL][lL]")}
            conf_path = base_dir / "dgVoodoo.conf"
            extra_conf = {
                "dgVoodoo.conf": conf_path.read_text(encoding="utf-8", errors="replace")
                if conf_path.is_file() else dgv_conf_v2
            }
            if want(f"wine-{label}-g2") and g2_win.is_file() and "glide2x.dll" in dll_names:
                tname = f"wine-{label}-g2"
                print(f"Running {tname} ...", flush=True)
                reports.append(run_wine_target(
                    tname, g2_win, dll_dir, extra_conf, {}, args.timeout,
                ))
            if want(f"wine-{label}-g3") and g3_win.is_file() and "glide3x.dll" in dll_names:
                tname = f"wine-{label}-g3"
                print(f"Running {tname} ...", flush=True)
                reports.append(run_wine_target(
                    tname, g3_win, dll_dir, extra_conf, {}, args.timeout,
                ))

    md = render_markdown(reports)
    print("\n" + md)

    if args.out_md:
        Path(args.out_md).write_text(md, encoding="utf-8")
        print(f"Wrote Markdown matrix to {args.out_md}")
    if args.out_json:
        Path(args.out_json).write_text(json.dumps(reports, indent=2), encoding="utf-8")
        print(f"Wrote JSON bundle to {args.out_json}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
