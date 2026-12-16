#!/usr/bin/env python3
"""Aggregate glide-ng per-frame perf_*.csv telemetry captures into Markdown or JSON.

Pure Python 3.8+ standard library tool for real-game profiling passes.
Matches the CSV schema emitted by src/core/Telemetry.cpp.
"""

import argparse
import csv
import json
import math
import re
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

# Exact metric columns emitted by TelemetryManager::ConfigurePerfLog() in src/core/Telemetry.cpp.
METRIC_COLUMNS: Tuple[str, ...] = (
    "tris_drawn",
    "draw_calls",
    "state_flushes",
    "tex_uploads",
    "tex_upload_bytes",
    "lfb_reads",
    "lfb_writes",
    "lfb_read_bytes",
    "lfb_write_bytes",
    "wrapper_cpu_ms",
    "state_cpu_ms",
    "tex_cpu_ms",
    "lfb_cpu_ms",
)

DEFAULT_WRAPPER_P95_THRESHOLD_MS = 2.0
DEFAULT_PSO_WARMUP_FRAMES = 60

_LOG_BACKEND_RE = re.compile(
    r"(?:backend\s*[:=]\s*|Initializing\s+)(vulkan|opengl_es|software)",
    re.IGNORECASE,
)


def percentile(values: Sequence[float], pct: float) -> float:
    """Compute linear-interpolated percentile (0..100) for a sequence of floats."""
    if not values:
        return 0.0
    ordered = sorted(values)
    if len(ordered) == 1:
        return float(ordered[0])
    pos = (pct / 100.0) * (len(ordered) - 1)
    lo = int(math.floor(pos))
    hi = int(math.ceil(pos))
    if lo == hi:
        return float(ordered[lo])
    frac = pos - lo
    return float(ordered[lo] + (ordered[hi] - ordered[lo]) * frac)


def mean(values: Sequence[float]) -> float:
    """Compute arithmetic mean, returning 0.0 for empty sequences."""
    if not values:
        return 0.0
    return float(sum(values) / len(values))


def _safe_float(row: Dict[str, str], key: str) -> float:
    raw = row.get(key, "")
    if raw is None or raw == "":
        return 0.0
    try:
        return float(raw)
    except ValueError:
        return 0.0


def _safe_int(row: Dict[str, str], key: str, fallback: int = 0) -> int:
    raw = row.get(key, "")
    if raw is None or raw == "":
        return fallback
    try:
        return int(float(raw))
    except ValueError:
        return fallback


def find_matching_log(csv_path: Path) -> Optional[Path]:
    """Find a sibling *.log file matching perf_<tag>.csv (i.e. <tag>.log or perf_<tag>.log)."""
    stem = csv_path.stem
    candidates: List[Path] = []
    if stem.startswith("perf_") and len(stem) > len("perf_"):
        tag = stem[len("perf_"):]
        candidates.append(csv_path.with_name(f"{tag}.log"))
    candidates.append(csv_path.with_suffix(".log"))
    for cand in candidates:
        if cand.is_file():
            return cand
    return None


def parse_log_summary(log_path: Path) -> Dict[str, Any]:
    """Extract lightweight metadata (backend, warn/error counts) from a matching *.log file."""
    backend: Optional[str] = None
    warn_count = 0
    error_count = 0
    try:
        with log_path.open("r", encoding="utf-8", errors="replace") as handle:
            for line in handle:
                if backend is None:
                    match = _LOG_BACKEND_RE.search(line)
                    if match:
                        backend = match.group(1).lower()
                if "[WARN]" in line or "[WARNING]" in line:
                    warn_count += 1
                elif "[ERROR]" in line or "[FATAL]" in line:
                    error_count += 1
    except OSError:
        return {}
    return {
        "backend": backend,
        "warn_count": warn_count,
        "error_count": error_count,
    }


def derive_title(csv_path: Path, disambiguate: bool = False) -> str:
    """Derive a concise title/run identifier from a perf_*.csv path."""
    stem = csv_path.stem
    name = stem[len("perf_"):] if stem.startswith("perf_") and len(stem) > len("perf_") else stem
    if not disambiguate:
        return name
    parent = csv_path.parent
    if parent.name == "logs" and parent.parent.name:
        return f"{parent.parent.name}/{name}"
    if parent.name:
        return f"{parent.name}/{name}"
    return name


def discover_csv_files(inputs: Sequence[Path]) -> List[Path]:
    """Expand file and directory arguments into a deduplicated, sorted list of CSV files."""
    found: List[Path] = []
    seen = set()
    for item in inputs:
        if item.is_file():
            resolved = item.resolve()
            if resolved not in seen:
                seen.add(resolved)
                found.append(item)
        elif item.is_dir():
            for match in sorted(item.rglob("perf_*.csv")):
                if match.is_file():
                    resolved = match.resolve()
                    if resolved not in seen:
                        seen.add(resolved)
                        found.append(match)
        else:
            raise FileNotFoundError(f"Input path does not exist: {item}")
    return found


def summarize_csv(
    csv_path: Path,
    *,
    title: Optional[str] = None,
    wrapper_p95_threshold_ms: float = DEFAULT_WRAPPER_P95_THRESHOLD_MS,
    pso_warmup_frames: int = DEFAULT_PSO_WARMUP_FRAMES,
) -> Dict[str, Any]:
    """Parse a single perf_*.csv file and compute summary statistics and anomaly flags."""
    series: Dict[str, List[float]] = {col: [] for col in METRIC_COLUMNS}
    frame_count = 0
    total_pso_builds = 0
    mid_run_pso_builds = 0
    total_lfb_reads = 0

    with csv_path.open("r", encoding="utf-8", errors="replace", newline="") as handle:
        reader = csv.DictReader(handle)
        if reader.fieldnames is None:
            raise ValueError(f"CSV file is empty or missing header: {csv_path}")

        for row in reader:
            if not row:
                continue
            frame_raw = (row.get("frame") or "").strip()
            # Skip blank lines or repeated header rows from appended sessions.
            if frame_raw == "" or frame_raw == "frame":
                continue

            frame_idx = _safe_int(row, "frame", fallback=frame_count)
            for col in METRIC_COLUMNS:
                series[col].append(_safe_float(row, col))

            lfb_r = _safe_int(row, "lfb_reads", fallback=0)
            total_lfb_reads += lfb_r

            pso = _safe_int(row, "pso_builds", fallback=0)
            total_pso_builds += pso
            if frame_idx >= pso_warmup_frames and pso > 0:
                mid_run_pso_builds += pso

            frame_count += 1

    metrics: Dict[str, Dict[str, float]] = {}
    for col in METRIC_COLUMNS:
        vals = series[col]
        metrics[col] = {
            "mean": round(mean(vals), 4),
            "p95": round(percentile(vals, 95.0), 4),
        }

    anomalies: List[Dict[str, Any]] = []
    if total_lfb_reads > 0:
        anomalies.append(
            {
                "code": "lfb_reads",
                "message": (
                    f"lfb_reads > 0 (total={total_lfb_reads}, "
                    f"mean={metrics['lfb_reads']['mean']:.2f}/f)"
                ),
            }
        )
    wrapper_p95 = metrics["wrapper_cpu_ms"]["p95"]
    if wrapper_p95 > wrapper_p95_threshold_ms:
        anomalies.append(
            {
                "code": "high_wrapper_cpu_p95",
                "message": (
                    f"P95 wrapper_cpu_ms > {wrapper_p95_threshold_ms:.1f}ms "
                    f"({wrapper_p95:.2f}ms)"
                ),
            }
        )
    if mid_run_pso_builds > 0:
        anomalies.append(
            {
                "code": "mid_run_pso_builds",
                "message": (
                    f"mid-run pso_builds > 0 ({mid_run_pso_builds} builds at "
                    f"frame >= {pso_warmup_frames})"
                ),
            }
        )

    log_path = find_matching_log(csv_path)
    log_summary = parse_log_summary(log_path) if log_path is not None else None

    return {
        "title": title or derive_title(csv_path),
        "csv_path": str(csv_path),
        "log_path": str(log_path) if log_path is not None else None,
        "log_summary": log_summary,
        "frame_count": frame_count,
        "metrics": metrics,
        "total_pso_builds": total_pso_builds,
        "mid_run_pso_builds": mid_run_pso_builds,
        "total_lfb_reads": total_lfb_reads,
        "anomalies": anomalies,
    }


def summarize_inputs(
    inputs: Sequence[Path],
    *,
    wrapper_p95_threshold_ms: float = DEFAULT_WRAPPER_P95_THRESHOLD_MS,
    pso_warmup_frames: int = DEFAULT_PSO_WARMUP_FRAMES,
) -> Dict[str, Any]:
    """Summarize all discovered perf_*.csv files into a report dictionary."""
    csv_files = discover_csv_files(inputs)
    raw_names = [derive_title(p, disambiguate=False) for p in csv_files]
    has_duplicates = len(raw_names) != len(set(raw_names))

    titles = [
        summarize_csv(
            path,
            title=derive_title(path, disambiguate=has_duplicates),
            wrapper_p95_threshold_ms=wrapper_p95_threshold_ms,
            pso_warmup_frames=pso_warmup_frames,
        )
        for path in csv_files
    ]
    return {
        "schema_version": 1,
        "thresholds": {
            "wrapper_cpu_p95_ms": wrapper_p95_threshold_ms,
            "pso_warmup_frames": pso_warmup_frames,
        },
        "titles": titles,
    }


def format_markdown(report: Dict[str, Any]) -> str:
    """Render a telemetry summary report as a GitHub-Flavored Markdown table."""
    titles = report.get("titles", [])
    if not titles:
        return "No `perf_*.csv` telemetry files found.\n"

    lines: List[str] = [
        "# Telemetry Summary",
        "",
        (
            "| Title | Frames | Tris (mean / P95) | Draws (mean / P95) | "
            "Flushes (mean / P95) | Tex Up (mean / P95) | Tex KB (mean / P95) | "
            "LFB R/W (mean) | LFB KB R/W (mean) | Wrap CPU ms (mean / P95) | "
            "State / Tex / LFB ms (P95) | PSO (total / mid) | Anomalies |"
        ),
        (
            "| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | "
            "---: | ---: | ---: | ---: | :--- |"
        ),
    ]

    flagged: List[Tuple[str, List[Dict[str, Any]]]] = []
    for entry in titles:
        m = entry["metrics"]
        title = entry["title"]
        log_sum = entry.get("log_summary") or {}
        if log_sum.get("backend"):
            title_col = f"`{title}` ({log_sum['backend']})"
        else:
            title_col = f"`{title}`"

        anomalies = entry.get("anomalies", [])
        if anomalies:
            flagged.append((entry["title"], anomalies))
            anom_col = ", ".join(a["code"] for a in anomalies)
        else:
            anom_col = "OK"

        tex_kb_mean = m["tex_upload_bytes"]["mean"] / 1024.0
        tex_kb_p95 = m["tex_upload_bytes"]["p95"] / 1024.0
        lfb_r_kb = m["lfb_read_bytes"]["mean"] / 1024.0
        lfb_w_kb = m["lfb_write_bytes"]["mean"] / 1024.0

        lines.append(
            f"| {title_col} "
            f"| {entry['frame_count']} "
            f"| {m['tris_drawn']['mean']:.1f} / {m['tris_drawn']['p95']:.1f} "
            f"| {m['draw_calls']['mean']:.1f} / {m['draw_calls']['p95']:.1f} "
            f"| {m['state_flushes']['mean']:.1f} / {m['state_flushes']['p95']:.1f} "
            f"| {m['tex_uploads']['mean']:.1f} / {m['tex_uploads']['p95']:.1f} "
            f"| {tex_kb_mean:.1f} / {tex_kb_p95:.1f} "
            f"| {m['lfb_reads']['mean']:.2f} / {m['lfb_writes']['mean']:.2f} "
            f"| {lfb_r_kb:.1f} / {lfb_w_kb:.1f} "
            f"| {m['wrapper_cpu_ms']['mean']:.2f} / {m['wrapper_cpu_ms']['p95']:.2f} "
            f"| {m['state_cpu_ms']['p95']:.2f} / {m['tex_cpu_ms']['p95']:.2f} / {m['lfb_cpu_ms']['p95']:.2f} "
            f"| {entry['total_pso_builds']} / {entry['mid_run_pso_builds']} "
            f"| {anom_col} |"
        )

    if flagged:
        lines.extend(["", "## Flagged Anomalies", ""])
        for title, items in flagged:
            details = "; ".join(item["message"] for item in items)
            lines.append(f"- **{title}**: {details}")

    lines.append("")
    return "\n".join(lines)


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Aggregate glide-ng perf_*.csv telemetry captures (and optional matching "
            "*.log files) into Markdown or JSON summaries with automatic anomaly flags."
        )
    )
    parser.add_argument(
        "inputs",
        nargs="+",
        type=Path,
        help="One or more perf_*.csv files or directories containing perf_*.csv files.",
    )
    fmt_group = parser.add_mutually_exclusive_group()
    fmt_group.add_argument(
        "--markdown",
        action="store_true",
        help="Emit a Markdown summary table (default).",
    )
    fmt_group.add_argument(
        "--json",
        action="store_true",
        help="Emit structured JSON output.",
    )
    parser.add_argument(
        "--wrapper-p95-threshold",
        type=float,
        default=DEFAULT_WRAPPER_P95_THRESHOLD_MS,
        help=f"Flag P95 wrapper_cpu_ms above this threshold in ms (default: {DEFAULT_WRAPPER_P95_THRESHOLD_MS}).",
    )
    parser.add_argument(
        "--pso-warmup-frames",
        type=int,
        default=DEFAULT_PSO_WARMUP_FRAMES,
        help=f"Treat pso_builds at frame >= N as mid-run anomalies (default: {DEFAULT_PSO_WARMUP_FRAMES}).",
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        default=None,
        help="Optional output file path (defaults to stdout).",
    )
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    try:
        report = summarize_inputs(
            args.inputs,
            wrapper_p95_threshold_ms=args.wrapper_p95_threshold,
            pso_warmup_frames=args.pso_warmup_frames,
        )
    except (FileNotFoundError, ValueError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1

    if args.json:
        rendered = json.dumps(report, indent=2) + "\n"
    else:
        rendered = format_markdown(report)

    if args.output is not None:
        args.output.write_text(rendered, encoding="utf-8")
    else:
        sys.stdout.write(rendered)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
