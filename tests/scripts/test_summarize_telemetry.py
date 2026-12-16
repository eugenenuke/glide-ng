#!/usr/bin/env python3
"""Unit tests for scripts/summarize_telemetry.py."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT_PATH = REPO_ROOT / "scripts" / "summarize_telemetry.py"

sys.path.insert(0, str(REPO_ROOT / "scripts"))
import summarize_telemetry as st  # noqa: E402

CSV_HEADER = (
    "frame,timestamp_ms,frame_ms,render_ms,present_ms,cap_sleep_ms,fps,"
    "draw_calls,state_flushes,tris_processed,tris_drawn,lfb_reads,lfb_writes,"
    "lfb_read_bytes,lfb_write_bytes,tex_uploads,tex_upload_bytes,pso_builds,"
    "wrapper_cpu_ms,app_cpu_ms,draw_cpu_ms,tex_cpu_ms,lfb_cpu_ms,state_cpu_ms\n"
)


def make_row(
    frame: int,
    *,
    tris_drawn: int = 500,
    draw_calls: int = 40,
    state_flushes: int = 20,
    tex_uploads: int = 2,
    tex_upload_bytes: int = 4096,
    lfb_reads: int = 0,
    lfb_writes: int = 0,
    lfb_read_bytes: int = 0,
    lfb_write_bytes: int = 0,
    pso_builds: int = 0,
    wrapper_cpu_ms: float = 0.80,
    state_cpu_ms: float = 0.15,
    tex_cpu_ms: float = 0.10,
    lfb_cpu_ms: float = 0.05,
) -> str:
    return (
        f"{frame},{frame * 16.667:.3f},16.667,4.000,0.500,12.167,60.00,"
        f"{draw_calls},{state_flushes},{tris_drawn},{tris_drawn},"
        f"{lfb_reads},{lfb_writes},{lfb_read_bytes},{lfb_write_bytes},"
        f"{tex_uploads},{tex_upload_bytes},{pso_builds},"
        f"{wrapper_cpu_ms:.3f},3.200,0.500,{tex_cpu_ms:.3f},{lfb_cpu_ms:.3f},{state_cpu_ms:.3f}\n"
    )


class TestSummarizeTelemetry(unittest.TestCase):
    def test_clean_capture_metrics_and_no_anomalies(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            csv_path = Path(tmp) / "perf_gng_vk_clean.csv"
            rows = [CSV_HEADER]
            # Startup PSO build on frame 0 (within warmup), clean frames thereafter.
            for idx in range(100):
                rows.append(
                    make_row(
                        idx,
                        tris_drawn=100 + idx,
                        draw_calls=10 + (idx % 5),
                        state_flushes=5,
                        tex_uploads=1,
                        tex_upload_bytes=2048,
                        pso_builds=3 if idx == 0 else 0,
                        wrapper_cpu_ms=0.50 + (idx * 0.01),
                        state_cpu_ms=0.10,
                        tex_cpu_ms=0.20,
                        lfb_cpu_ms=0.0,
                    )
                )
            csv_path.write_text("".join(rows), encoding="utf-8")

            summary = st.summarize_csv(csv_path)
            self.assertEqual(summary["title"], "gng_vk_clean")
            self.assertEqual(summary["frame_count"], 100)
            self.assertEqual(summary["total_pso_builds"], 3)
            self.assertEqual(summary["mid_run_pso_builds"], 0)
            self.assertEqual(summary["total_lfb_reads"], 0)
            self.assertEqual(summary["anomalies"], [])

            m = summary["metrics"]
            self.assertAlmostEqual(m["tris_drawn"]["mean"], 149.5, places=2)
            self.assertAlmostEqual(m["tris_drawn"]["p95"], 194.05, places=2)
            self.assertAlmostEqual(m["wrapper_cpu_ms"]["p95"], 1.4405, places=3)
            self.assertAlmostEqual(m["tex_upload_bytes"]["mean"], 2048.0, places=2)

    def test_anomaly_detection_all_three_flags(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            csv_path = Path(tmp) / "perf_anomalous.csv"
            rows = [CSV_HEADER]
            for idx in range(80):
                rows.append(
                    make_row(
                        idx,
                        lfb_reads=1 if idx == 10 else 0,
                        lfb_read_bytes=614400 if idx == 10 else 0,
                        lfb_writes=2,
                        lfb_write_bytes=8192,
                        pso_builds=2 if idx == 70 else 0,
                        wrapper_cpu_ms=3.5 if idx >= 70 else 1.0,
                        lfb_cpu_ms=1.2 if idx == 10 else 0.1,
                    )
                )
            csv_path.write_text("".join(rows), encoding="utf-8")

            summary = st.summarize_csv(csv_path)
            codes = {a["code"] for a in summary["anomalies"]}
            self.assertEqual(
                codes,
                {"lfb_reads", "high_wrapper_cpu_p95", "mid_run_pso_builds"},
            )
            self.assertEqual(summary["total_lfb_reads"], 1)
            self.assertEqual(summary["total_pso_builds"], 2)
            self.assertEqual(summary["mid_run_pso_builds"], 2)

    def test_directory_discovery_matching_log_and_cli_formats(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            game_a_logs = root / "tomb-raider" / "logs"
            game_b_logs = root / "unreal" / "logs"
            game_a_logs.mkdir(parents=True)
            game_b_logs.mkdir(parents=True)

            # Intentionally use the same filename in both dirs to verify disambiguation.
            (game_a_logs / "perf_gng_vk.csv").write_text(
                CSV_HEADER + make_row(0, tris_drawn=200) + make_row(1, tris_drawn=300),
                encoding="utf-8",
            )
            (game_a_logs / "gng_vk.log").write_text(
                "[INFO] [Core] backend = vulkan\n[WARN] [Tex] palette fallback\n",
                encoding="utf-8",
            )

            (game_b_logs / "perf_gng_vk.csv").write_text(
                CSV_HEADER
                + make_row(0, tris_drawn=1000, wrapper_cpu_ms=2.5)
                + CSV_HEADER  # repeated header from appended session should be skipped
                + make_row(65, tris_drawn=1200, pso_builds=1, wrapper_cpu_ms=2.8),
                encoding="utf-8",
            )

            # JSON CLI output
            proc_json = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(root), "--json"],
                check=True,
                capture_output=True,
                text=True,
            )
            payload = json.loads(proc_json.stdout)
            self.assertEqual(len(payload["titles"]), 2)
            by_title = {item["title"]: item for item in payload["titles"]}
            self.assertIn("tomb-raider/gng_vk", by_title)
            self.assertIn("unreal/gng_vk", by_title)

            tr = by_title["tomb-raider/gng_vk"]
            self.assertEqual(tr["log_summary"]["backend"], "vulkan")
            self.assertEqual(tr["log_summary"]["warn_count"], 1)
            self.assertEqual(tr["anomalies"], [])

            un = by_title["unreal/gng_vk"]
            self.assertEqual(un["frame_count"], 2)
            self.assertIsNone(un["log_path"])
            self.assertEqual(
                {a["code"] for a in un["anomalies"]},
                {"high_wrapper_cpu_p95", "mid_run_pso_builds"},
            )

            # Markdown CLI output
            proc_md = subprocess.run(
                [sys.executable, str(SCRIPT_PATH), str(root), "--markdown"],
                check=True,
                capture_output=True,
                text=True,
            )
            self.assertIn("# Telemetry Summary", proc_md.stdout)
            self.assertIn("`tomb-raider/gng_vk` (vulkan)", proc_md.stdout)
            self.assertIn("## Flagged Anomalies", proc_md.stdout)
            self.assertIn("mid-run pso_builds > 0", proc_md.stdout)

    def test_header_only_csv_handled_gracefully(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            csv_path = Path(tmp) / "perf_empty.csv"
            csv_path.write_text(CSV_HEADER, encoding="utf-8")
            summary = st.summarize_csv(csv_path)
            self.assertEqual(summary["frame_count"], 0)
            self.assertEqual(summary["total_pso_builds"], 0)
            self.assertEqual(summary["anomalies"], [])


if __name__ == "__main__":
    unittest.main()
