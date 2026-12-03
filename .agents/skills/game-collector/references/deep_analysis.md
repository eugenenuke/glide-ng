# Deep Analysis & Catalog PR Workflow (Opt-In Pro Mode)

Load this reference **only** when the user asks for **Deep / Pro** verification (visual diffing across backends, targeted API tracing, crash backtraces, RenderDoc captures, or preparing a `docs/catalog/` PR).

Keep outputs scoped: never paste giant raw `trace` files, `objdump` listings, or multi-megabyte archives directly into context.

---

## 1. Visual Cross-Backend Audit (Same Scene, Clean HUD)

Disable the HUD (`GLIDE_NG_HUD=0`) for gallery shots. Capture matching lossless `.png` frames at the **same camera spot** across all three backends (plus a baseline non-Glide renderer if the game ships one, e.g. DOS VGA/SVGA or Win32 Software/D3D):

| Slot | Filename convention | Purpose |
| :--- | :--- | :--- |
| Title / menu | `01_menu_vk.png` | Verifies font clarity, gamma, front-buffer LFB flushes, chroma-key edges |
| Baseline (software rasterizer) | `02_scene_sw.png` | Reference frame for alpha/fog/z-order/texturing parity |
| Vulkan 1× (`nearest`) | `03_scene_vk_1x.png` | Sharp authentic check against `sw` baseline |
| Vulkan 4× (`linear`, `no_dither_sub=1`) | `04_scene_vk_hq.png` | Checks MSAA seams, alpha-test edges, hairline UI gaps |
| OpenGL ES / WGL | `05_scene_gles.png` | Parity check vs Vulkan + `sw` |
| Effects / fog / HUD / cockpit | `06_fx_hud.png` | Tests table fog, translucent explosions, `grLfbWriteRegion`, `grGlideSetState` |
| Perf HUD frame *(bug report only)* | `07_hud_full.png` | Single shot with `GLIDE_NG_HUD=full` during slowdowns/stutters |

When reviewing screenshots visually, compare **`vk_1x` vs `sw`** and **`gles` vs `sw`** specifically for:
- Missing wireframe/HUD digits or clipped polygons (`oow` precision / vertex stride)
- Wrong fog color/density or flat skybox colors (`grFogMode` / `FOGCOORD` / `oow` clamp)
- Chroma-key halos or flipped/black transparent UI sprites (`grChromakeyMode` / `grAlphaTestFunction`)
- Un-swapped dark/stale menu patches (`FrontBufferFlushTimer` / direct LFB front writes)
- Dark/crushed blacks vs CRT gamma (`SST_GAMMA=1.3`..`1.7`)
- Texture seams / 1 px gaps on `msaa=4`

---

## 2. Frame-Windowed API Trace, Multi-Frame Snapshots & Visual Diffs

Full `trace` logs grow fast because every triangle is printed individually. Always identify the problem frame number **`[FNNNNNN]`** from the `info`/`debug` run (`summarize_log.py` highlights top spike/warn frames), then capture a **2–5 frame window** plus deterministic `.ppm` snapshot(s):

```bash
GLIDE_NG_BACKEND=vulkan \
  GLIDE_NG_LOG_LEVEL=trace \
  GLIDE_NG_TRACE_FRAMES=1419-1422 \
  GLIDE_NG_LOG_CATEGORIES=api,state,tex,lfb,draw \
  GLIDE_NG_LOG_FILE=logs/trace_1419_1422.log \
  FX_GLIDE_SNAPSHOT=screens/frame.ppm@1419,1420,1421 \
  <launch_command>
```

For single-run progression galleries across `vulkan`, `opengl_es`, and `software`, use periodic interval syntax (`@<start>+<step>[:<max>]` or `<dir>/@<start>+<step>[:<max>]`):

```bash
# Capture every 120 frames starting at frame 300 (up to 6 shots) into screens/vk/
FX_GLIDE_SNAPSHOT=screens/vk/@300+120:6 <launch_command>

# Equivalent glide-dosbox one-liners for DOS titles (writes under ./logs/)
./run.sh --vk --debug=3:1419-1422 --snap=logs/frame.ppm@1419,1420,1421 --tag=<label>
./run.sh --vk --debug=4 --tag=<label>

# Periodic X11 window capture (OpenGLide / non-glide-ng DOSBox):
python3 scripts/gallery_tool.py capture --out screens/og --match "DOSBox" --interval 2.0 --skip-black --skip-dup

# Extract sampled frames from a DOSBox-X / Staging ZMBV AVI capture:
python3 scripts/gallery_tool.py extract capture/game_000.avi --out screens/dbx-sw --fps 0.5 --skip-black

# Compare candidate captures against Software baseline (+ side-by-side amplified diff montages):
python3 scripts/gallery_tool.py compare screens/sw screens/vk --diff-dir screens/diff --montage --gain 4

# Convert raw .ppm / .png shots into compact WebP or PNG assets:
python3 scripts/gallery_tool.py pack screens/vk --out docs/catalog/games/<slug>/screenshots
```

For longer state/texture runs without triangle spam, drop `draw`:

```bash
GLIDE_NG_LOG_LEVEL=debug GLIDE_NG_LOG_CATEGORIES=-draw \
  GLIDE_NG_LOG_FILE=logs/nodraw.log <launch_command>
```

`pack_bundle.py` inspects `P6` `.ppm`, `.png`, and `.webp` headers as well.

---

## 3. Crash / Hang Backtraces & GPU Validation

### Live thread backtrace on a frozen Linux process (`gdb`)
*(Extract the matching `debug-symbols.zip` next to `libglide*.so` for source lines when using a release binary.)*

```bash
PID=$(pgrep -n -f 'dosbox|wine|\.exe')
gdb -batch -p "$PID" \
  -ex "set pagination off" \
  -ex "info threads" \
  -ex "thread apply all bt" > logs/backtrace.txt 2>&1
```

If already exited with `SIGSEGV`, grab `coredumpctl info -1 > logs/crash.txt 2>&1` (if enabled).

### Wine crash hints
Run with `WINEDEBUG=err+all,fixme-all,+seh,+loaddll` and check `logs/*_console.log` for:
- `Call from ... to unimplemented function` (missing export or ordinal mismatch)
- Access violation offsets (`0x00000000` null deref vs high address in `glide*.dll`)
- `Loaded Module` vs unexpected `system32` shim loading ahead of `glide-ng`
- Always redirect full `--winedebug` output directly to a file (`> logs/wine_trace.log 2>&1`) before running `grep`/`head` — piping `| tee ... | head` triggers `SIGPIPE` truncation during `explorer.exe` startup.

### Vulkan validation layer capture (Vulkan-only bugs)

```bash
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation \
  GLIDE_NG_LOG_LEVEL=debug GLIDE_NG_LOG_CONSOLE=1 \
  GLIDE_NG_LOG_FILE=logs/vkval.log \
  <launch_command> 2>&1 | tee logs/vkval_console.log
```

### RenderDoc single-frame capture (GPU-only rendering bugs)
If **`software` renders fine** while `vulkan` or `opengl_es` is wrong, capture **one** `.rdc` frame with RenderDoc (compress with `.zst`/`.zip` if small; note `pack_bundle.py`'s `--max-file-mb` default is `25 MB`).

---

## 4. Surgical Binary, Disc & Headless DOSBox Diagnostics (`scripts/dos_diag.py`)

Prefer [`scripts/dos_diag.py`](../../../../scripts/dos_diag.py) (pure Python stdlib) over one-off inline inspection scripts whenever diagnosing DOS/32 installers, disc layouts, extenders, or Wayland-safe headless DOSBox runs:

```bash
# Binary structure, extenders (DOS/4GW vs CauseWay), Glide linkage, entropy & multi-build diff
python3 scripts/dos_diag.py exe-info --compare --entropy <exe1> <exe2>
python3 scripts/dos_diag.py exe-strings <exe> --preset glide   # or dos-exec, audio, video, memory
python3 scripts/dos_diag.py exe-disasm <exe> --preset timer --limit 80  # or --range / --callers 0xADDR

# Read-only optical disc inspection/extraction (.iso, .cue+.bin, .mdf+.mds; no root mount)
python3 scripts/dos_diag.py disc info <image.cue>
python3 scripts/dos_diag.py disc ls <image.cue> --recursive --glob '*.exe'
python3 scripts/dos_diag.py disc extract <image.cue> AD --out /tmp/disc_out

# Non-interactive DOS MEM / env / IF / PIC IMR / IVT 08h/1Ch / DPMI / PIT probe
python3 scripts/dos_diag.py dosbox-probe --emu svn --hw-probe --sandbox-copy <game_dir>

# Wayland-safe sandboxed DOSBox run (auto dummy or Xvfb + xdotool steps + ffmpeg/import grab)
python3 scripts/dos_diag.py dosbox-run --emu dbx --sandbox-copy <game_dir> \
  --dos-env DOS16M=:8192 --cmd "SETUP.EXE" --step wait:2.5 --step key:Return --step shot:/tmp/shot.png
python3 scripts/dos_diag.py img-analyze /tmp/shot.png --diff
```

When `glide_recon.py` isn't enough (e.g., hunting the exact `grSstQueryHardware` branch, undocumented CLI flag, or embedded `.dll` version guard):
- Summarize findings as **factual, high-level notes** (`"checks fbiRev >= 0x102"`, `"supports -3dfx and -640x480"`).
- **Never** copy-paste large decompiled code blocks or copyrighted binary slices into public GitHub issues or catalog pages.

---

## 5. Preparing a `docs/catalog/` PR (Repo Maintainers / Contributors)

Follow [`docs/catalog/_templates/game-dos.md`](../../../../docs/catalog/_templates/game-dos.md) / [`game-win32.md`](../../../../docs/catalog/_templates/game-win32.md) and [`tech-writer`](../../tech-writer/SKILL.md):

1. **Hold commits until live user verification passes:** Test `game.sh`, presets, and patches live with the human first; migrate and commit into `docs/catalog/games/<slug>/` only after explicit user sign-off.
2. Create or update `docs/catalog/games/<slug>/` with:
   - **`glide-ng.ini`** (and optional `glide-ng.hq.ini` — minimal validated drop-in presets; no PII or machine paths)
   - **`game.sh`** (for `glide-dosbox` / `glide-wine` titles — sanitize private media roots to `${MEDIA_DIR}/<Title>` and remove personal paths or local runner overrides)
   - **`patches/*.json`** (optional SHA-256-verified declarative PE patches) and optional **`ddraw.ini`** (listed under the `Helper File(s)` header row in `README.md`)
   - **`README.md`** (canonical header table + 6 H2 sections, present tense, third-person voice, editions/executables with exact byte sizes, backend matrix, telemetry, quirks/controls, relative links only)
   - Optional `screenshots/` gallery encoded as lightweight `.webp` (`cwebp -q 82` or lossless for crisp HUD shots) — keep total size compact.
3. Add or update the title entry row inside `docs/catalog/README.md` (alphabetical, accurate counts).
4. **Run the full catalog validation suite before committing:**
   ```bash
   bash -n docs/catalog/games/<slug>/game.sh   # when game.sh is present
   python3 scripts/apply_catalog_patch.py --validate docs/catalog/games/<slug>/patches/*.json
   python3 tests/scripts/test_catalog_patch.py
   python3 tests/scripts/test_catalog_docs.py
   GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=software \
     ./build/bin/Glide3xWrapperTests "[Catalog]"
   ```
5. Verify zero leaked paths (`/home/`, `/Users/`, `C:\Users\`, personal hostnames/usernames), zero first-person pronouns, zero broken relative links, and zero copyrighted binary files before committing.
