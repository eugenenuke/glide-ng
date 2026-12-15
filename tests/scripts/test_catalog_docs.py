#!/usr/bin/env python3
"""Automated lint for glide-ng catalog game cards and templates.

Enforces the canonical header table order, required H2 sections, release-bundle
path hygiene, zero PII/local-path leaks, and relative Markdown link resolution
across docs/catalog/games/*/README.md and docs/catalog/_templates/*.md.
"""

import os
import re
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CATALOG_GAMES_DIR = os.path.join(REPO_ROOT, "docs", "catalog", "games")
TEMPLATES_DIR = os.path.join(REPO_ROOT, "docs", "catalog", "_templates")

REQUIRED_HEADERS = [
    "Category",
    "Year",
    "Platform(s)",
    "Glide API & Version",
    "Glide Resolution(s)",
    "Frame Pacing",
    "Recommended Card Profile",
    "Verified Backends",
    "Preset File(s)",
    "Status",
]

ALLOWED_HEADER_ORDER = [
    "Category",
    "Year",
    "Platform(s)",
    "Glide API & Version",
    "Glide Resolution(s)",
    "Frame Pacing",
    "Recommended Card Profile",
    "Verified Backends",
    "Preset File(s)",
    "Helper File(s)",
    "Status",
]

REQUIRED_H2 = [
    "Overview",
    "Editions, Patches & Executables",
    "Setup & Launch",
    "Visual Progression Gallery",
    "Visual Quality & Performance Tuning",
    "Quirks, Known Issues & Controls",
]

FORBIDDEN_PATH_RE = re.compile(
    r"(?:build_release/|build/(?:dos|lib|win32)/|draft launcher preset|/home/|/Users/|C:\\Users\\)"
)
FORBIDDEN_TELEMETRY_RE = re.compile(
    r"(?:"
    r"\b\d+\s*(?:CRIT|WARN)\b|"
    r"\bCRIT\s*/\s*WARN\b|"
    r"Verified Test Matrix|"
    r"wrapper CPU|avg wrapper|ms wrapper|"
    r"median FPS|avg FPS|1% low|\bp(?:50|95|99)\s*=|"
    r"PSO builds?|total PSO|"
    r"Measured (?:Vulkan|throughput|performance)|"
    r"Reference Performance|"
    r"Verified Vulkan [^|\n]*telemetry"
    r")"
)
MD_LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")


class CatalogDocsLintTests(unittest.TestCase):
    def _collect_game_cards(self):
        cards = []
        for slug in sorted(os.listdir(CATALOG_GAMES_DIR)):
            readme = os.path.join(CATALOG_GAMES_DIR, slug, "README.md")
            if os.path.isfile(readme):
                cards.append((slug, readme))
        return cards

    def test_templates_exist(self):
        for name in ("game-dos.md", "game-win32.md"):
            path = os.path.join(TEMPLATES_DIR, name)
            self.assertTrue(os.path.isfile(path), f"Missing catalog template: {path}")
            with open(path, encoding="utf-8") as fh:
                txt = fh.read()
            h2s = re.findall(r"^##\s+(.+)$", txt, re.M)
            self.assertEqual(h2s, REQUIRED_H2, f"Template {name} H2 mismatch: {h2s}")

    def test_all_game_cards_conform(self):
        cards = self._collect_game_cards()
        self.assertGreaterEqual(len(cards), 40, "Expected at least 40 catalog game cards")
        errors = []

        for slug, path in cards:
            with open(path, encoding="utf-8") as fh:
                txt = fh.read()
            card_dir = os.path.dirname(path)

            # 1. Header table rows & canonical order
            head = txt.split("\n---", 1)[0]
            headers = [
                m.group(1).strip()
                for m in re.finditer(r"^\|\s*\*\*([^*]+)\*\*\s*\|", head, re.M)
            ]
            for req in REQUIRED_HEADERS:
                if req not in headers:
                    errors.append(f"{slug}: missing required header row '{req}'")
            unknown = [h for h in headers if h not in ALLOWED_HEADER_ORDER]
            if unknown:
                errors.append(f"{slug}: unknown header row(s): {unknown}")
            expected_order = [h for h in ALLOWED_HEADER_ORDER if h in headers]
            if headers != expected_order:
                errors.append(
                    f"{slug}: header order mismatch (got {headers}, expected {expected_order})"
                )

            # 2. Canonical 6 H2 headings in exact order
            h2s = re.findall(r"^##\s+(.+)$", txt, re.M)
            if h2s != REQUIRED_H2:
                errors.append(f"{slug}: H2 headings mismatch (got {h2s}, expected {REQUIRED_H2})")

            # 3. Forbidden dev build paths / PII / stale draft notices
            for m in FORBIDDEN_PATH_RE.finditer(txt):
                line_no = txt.count("\n", 0, m.start()) + 1
                errors.append(f"{slug}:{line_no}: forbidden pattern '{m.group(0)}'")

            # 3b. Forbidden per-run log counts / wrapper telemetry / benchmark dumps
            for m in FORBIDDEN_TELEMETRY_RE.finditer(txt):
                line_no = txt.count("\n", 0, m.start()) + 1
                errors.append(
                    f"{slug}:{line_no}: forbidden log/telemetry dump '{m.group(0)}' "
                    "(keep game cards focused on player-facing setup & tuning)"
                )

            # 4. Uniform screenshot directory name (screenshots/, never gallery/)
            gallery_dir = os.path.join(card_dir, "gallery")
            if os.path.isdir(gallery_dir):
                errors.append(
                    f"{slug}: forbidden 'gallery/' directory (use 'screenshots/' uniformly)"
                )

            # 5. Relative Markdown link resolution
            for m in MD_LINK_RE.finditer(txt):
                raw_target = m.group(1).strip().split()[0]
                if not raw_target or raw_target.startswith(("#", "http://", "https://", "mailto:")):
                    continue
                rel_path = raw_target.split("#", 1)[0]
                if not rel_path:
                    continue
                if rel_path.startswith(("./gallery/", "gallery/")):
                    line_no = txt.count("\n", 0, m.start()) + 1
                    errors.append(
                        f"{slug}:{line_no}: forbidden './gallery/' link '{raw_target}' "
                        "(use './screenshots/' uniformly)"
                    )
                resolved = os.path.normpath(os.path.join(card_dir, rel_path))
                if not os.path.exists(resolved):
                    line_no = txt.count("\n", 0, m.start()) + 1
                    errors.append(
                        f"{slug}:{line_no}: broken relative link '{raw_target}' -> '{resolved}'"
                    )

        if errors:
            self.fail("Catalog docs lint failed:\n  " + "\n  ".join(errors))


if __name__ == "__main__":
    unittest.main()
