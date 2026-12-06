#!/usr/bin/env python3
"""Compare probe_sig pixel hashes between a reference conformance JSON (e.g., 86Box)
and one or more target conformance JSONs (e.g., glide-ng Software/Vulkan/OpenGL ES).

Highlights tests where both reference and target PASS yet their 32-bit FNV-1a
probe_sig differs (revealing 1-LSB rounding, Gouraud, bilinear, W-buffer, or
dither/quantization deltas that pass tolerance checks).

SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import json
import sys
from pathlib import Path


def load_tests(path: Path):
    data = json.loads(path.read_text(encoding="utf-8"))
    meta = f"{data.get('hardware', '?')} ({data.get('version', '?')})"
    by_id = {t["id"]: t for t in data.get("tests", [])}
    return meta, by_id


def main() -> int:
    ap = argparse.ArgumentParser(description="Diff conformance probe_sig hashes against a reference JSON.")
    ap.add_argument("ref_json", type=Path, help="Reference conformance JSON (e.g., 86Box hardware baseline)")
    ap.add_argument("target_jsons", type=Path, nargs="+", help="One or more target conformance JSONs")
    ap.add_argument("--all", action="store_true", help="Show matching tests as well as diffs")
    args = ap.parse_args()

    ref_meta, ref_tests = load_tests(args.ref_json)
    print(f"Reference: {args.ref_json.name} — {ref_meta}")

    for tpath in args.target_jsons:
        tmeta, ttests = load_tests(tpath)
        both_pass = 0
        exact_sig = 0
        diffs = []
        for tid, rt in ref_tests.items():
            tt = ttests.get(tid)
            if not tt:
                continue
            if rt.get("status") == "PASS" and tt.get("status") == "PASS":
                both_pass += 1
                rsig = rt.get("probe_sig", "")
                tsig = tt.get("probe_sig", "")
                if rsig == tsig:
                    exact_sig += 1
                    if args.all:
                        diffs.append((tid, "EXACT", rsig, tsig, rt.get("observed", ""), tt.get("observed", "")))
                else:
                    diffs.append((tid, "DIFF", rsig, tsig, rt.get("observed", ""), tt.get("observed", "")))

        pct = (100.0 * exact_sig / both_pass) if both_pass else 0.0
        print(f"\nTarget: {tpath.name} — {tmeta}")
        print(f"  Bit-exact probe_sig on mutually PASSing tests: {exact_sig}/{both_pass} ({pct:.1f}%)")
        for tid, kind, rsig, tsig, robs, tobs in diffs:
            if kind == "DIFF":
                print(f"  [DIFF ] {tid:30s} ref={rsig} vs tgt={tsig}")
                if robs != tobs:
                    print(f"          ref: {robs}")
                    print(f"          tgt: {tobs}")
            elif args.all:
                print(f"  [EXACT] {tid:30s} sig={rsig}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
