# glide-ng Roadmap

Forward-looking engineering roadmap for `glide-ng`. Completed pre-beta work is archived in [docs/HISTORY.md](HISTORY.md), and released changes are tracked in [CHANGELOG.md](../CHANGELOG.md).

> **Task Verification Policy (3-State Gate)**
> - `[ ] PENDING` — Planned, not started.
> - `[~] IMPLEMENTED — AWAITING USER VERIFICATION` — Implemented and passing automated checks; awaiting manual developer confirmation.
> - `[x] DONE (USER CONFIRMED — YYYY-MM-DD)` — Verified and confirmed.

---

## Recently Completed

### M15 — Flagship Standalone 3dfx Showcase Demos (*The Amber & Chrome Observatory*)
- **Status**: `[x] DONE (USER CONFIRMED — 2026-12-26)`
- **Scope**:
  - `[x]` Built a shared pure-C99 procedural demo framework (`demos/observatory/common/`: `obs_math.h` with 5-plane frustum clipping, `obs_geom.h`, `obs_texgen.h`, `obs_hud.h`, `obs_cli.h`) verified by `tests/glide3/test_observatory_framework.cpp`.
  - `[x]` Shipped **Chapters I–II** (`obs_01_crucible`, `obs_02_orrery`) for **Glide 2.x** across Linux, Win32 (`MSVCRT.DLL` + `i586`), and DOS/32 CauseWay (`GLIDE2X.OVL`), exercising multi-pass `GR_FOG_ADD2`/`MULT2` + `PREFOG_COLOR`, 1-TMU vs. 2-TMU parity, `grTexDetailControl`, planar mirror reflections, live `grClipWindow` Telescope PiP, 64-entry W-buffer fog, `grDepthBiasLevel` runes, chromakey grates, `P_8` animated palettes, `YIQ_422` NCC reliefs, `grGammaCorrectionValue` pulses, and `LFB_READ_ONLY`/`WRITE_ONLY` probes & HUDs.
  - `[x]` Shipped **Chapters III–IV** (`obs_03_tbuffer`, `obs_04_celestarium`) for **Glide 3.x + VSA-100 (`Voodoo5`)** across Linux and Win32, exercising 4× Spatial AA + `grClipWindow` split-screen wipe, T-Buffer Motion Blur, Depth of Field & Soft Reflections (`grTBufferWriteMaskExt`), 8-bit hardware stencil shadow volumes (Carmack's Reverse Z-fail), live `TEXTUREBUFFER` RTT scrying mirror, `COMBINE` 2× overbright & `SUB`/`REVSUB`, `grColorMaskExt`, `FOGCOORD`, `GR_TEXTURECLAMP_MIRROR_EXT`, and all 6 `TEXFMT` formats (`FXT1`, `DXT1`, `DXT3`, `DXT5`, `ARGB_8888`, `YUYV_422`) in `TEXUMA`.
  - `[x]` Documented the anthology, API coverage matrix, CLI options, and interactive hotkeys in [docs/user-guide/demos.md](user-guide/demos.md).

### M15b — Glide 2.11 (`glide.dll` / `libglide.so`) Conformance Suite (`feat/glide211-conformance`)
- **Status**: `[x] DONE (USER CONFIRMED — 2026-12-06)`
- **Scope**:
  - `[x]` Added standalone pure-C99 `glide211_conformance` (28 tests across Linux & Win98-compatible Win32 `MSVCRT.DLL` + `i586`, registered in CTest as `Glide211Conformance` and packaged in `tools.zip`).
  - `[x]` Verified `28/28 (100.0%)` across `glide-ng` (Vulkan, OpenGL ES, Software, Wine) and validated against authentic 3dfx Win98 `Glide(tm) Version 2.1.1` on 86Box 7.0 (`26/28 = 92.9%`) alongside dgVoodoo2, `gxvk`, and nGlide.

### M15a — 3dfx Glide 2.x / 3.x Conformance Suite, 86Box Hardware Baselines & Multi-Version `glide-wine`
- **Branch**: `feat/glide-conformance` (merged into `main`)
- **Status**: `[x] DONE (USER CONFIRMED — 2026-12-06)`
- **Scope**:
  - `[x]` Implemented standalone pure-C99 `glide2_conformance` (75 tests, 82.6% public ABI) and `glide3_conformance` (84 tests, 89.8% public ABI) across Linux, Win32 (Win98–11 `MSVCRT.DLL` + `i586`), and DOS/32 CauseWay (`GLIDE2X.OVL`), registered in CTest (`Glide2Conformance`, `Glide3ConformanceVoodoo5`) and packaged in `tools.zip`.
  - `[x]` Added CIS-like (`Expected` / `Observed` / `Source of Truth`) JSON & Markdown reporting, `--blocklist` / `--fail-tests` crash-guarding, deferred-clear preflight fallback, and multi-wrapper `scripts/run_conformance_matrix.py`.
  - `[x]` Validated against authentic 3dfx drivers on 86Box 7.0 (MS-DOS 6.22 SST-1 & Voodoo2; Windows 98 Voodoo2 & Voodoo3 3500) alongside DOSBox-X, DOSBox-Staging, dgVoodoo2 (2.45/2.63/2.8/2.8.2 + Napalm), nGlide 2.10, gxvk v0.1, OpenGLide, and `openglide-ng`, fixing 7 wrapper/backend conformance bugs and publishing [docs/developer-guide/conformance.md](developer-guide/conformance.md).
  - `[x]` Added multi-version wrapper selection (`<wrapper>@<version>`, e.g., `dgvoodoo@2.8.2`) and Lutris `dgvoodoo2` auto-discovery to `tools/glide-wine/` with 188 smoke assertions.

### M14 — Glide 2.11 (`glide.dll`) Frontend & Early SST-1 Title Support
- **Branch**: `feat/m14-glide211-dll` (merged into `main`)
- **Status**: `[x] DONE (USER CONFIRMED — 2026-11-19)`
- **Scope**:
  - `[x]` Implemented dedicated `src/glide211/` frontend library (`glide.dll` / `libglide.so`) with clean-room `include/glide211/glide.h` translating the pre-2.3 SST-1 ABI (`grSstOpen`, `grSstPassthruMode`, fixed-1024-pixel-stride `grLfbBegin`/`End`/`GetReadPtr`/`GetWritePtr`/`Origin`/`WriteMode`/`BypassMode` with cached BAR pointer reuse, `guFbReadRegion`/`guFbWriteRegion`, and authentic TMU0 VRAM budget enforcement in `guTexAllocateMemory`) onto `GlideWrapperCore`.
  - `[x]` Defaulted `glide.dll` / `libglide.so` to `VoodooGraphics` (SST-1, 4 MB FB, 1× 2 MB TMU) with API version `2.11`, added pre-`ShowWindow` Win32 host HWND discovery in `NativeSurfaceHost`, and implemented Vulkan `Win32Embedded` `grSstPassthruMode` (`SHOW_VGA` yield / `SHOW_SST1` reclaim) + `VK_ERROR_SURFACE_LOST_KHR` recovery.
  - `[x]` Validated end-to-end against *CyberGladiators* (27 dynamic `__stdcall` `GLIDE.DLL` imports) under Wine32 across Vulkan (`1×` & `4× MSAA`), OpenGL 3.3 Core (`1×` & `4× MSAA`), and Software (`1×` & `2×2 SSAA`), added headless multi-backend `Glide211WrapperTests`, and published `docs/catalog/games/cybergladiators/` with presets and Visual Progression Gallery.
  - `[x]` Added `[display] fullscreen = true` (`GLIDE_NG_FULLSCREEN=1`) borderless fullscreen override, dropped speculative Vulkan pipeline pre-warming, refactored Vulkan RAMDAC Gamma LUT to guest resolution + shared blit, added 32-bit CPU Vulkan VA guards, and added Win32 `SHOW_VGA → SHOW_SST1` style-change surface rebuild + one-shot foreground restore. *(Deferred follow-up for Wine32 `GLIDE_NG_FULLSCREEN=1` audio/input focus tracked in Backlog below.)*

### M13 — Repository Cleanup, Structured Documentation, GPL-3.0 Licensing & `0.8.0-beta.1` Versioning
- **Branch**: `chore/m13-repo-cleanup-docs-versioning` (merged into `main`, tagged `v0.8.0-beta.1`)
- **Status**: `[x] DONE (USER CONFIRMED — 2026-11-18)`
- **Scope**:
  - `[x]` Decouple Catch2 suites (106 tests) and standalone demos from external `refs/` and `ext_tests/` assets; remove deprecated test dumps and legacy harnesses.
  - `[x]` Remove third-party binaries/PDFs (`refs/`), ad-hoc `scratch/` scripts, and local-only `.gitmodules` from git (preserving local references under git-ignored `vendor/refs/`).
  - `[x]` Establish single-source SemVer 2.0 versioning (`VERSION` = `0.8.0-beta.1`), tag-aware `build_version.h`, Win32 PE `VS_VERSION_INFO`, `scripts/bump_version.sh`, and `[M13][Version]` Catch2 test.
  - `[x]` Add `.agents/skills/tech-writer/SKILL.md` and refactor `docs/` into `user-guide/`, `developer-guide/`, `catalog/`, `HISTORY.md`, `ROADMAP.md`, and root `CHANGELOG.md`.
  - `[x]` Establish pure `GPL-3.0-or-later` licensing (`LICENSE`, `THIRD_PARTY_NOTICES.md`): replace all 3dfx-licensed `include/` headers with clean-room ABI headers and replace 3dfx splash/banner binary assets (`assets/`, `EmbeddedAssets.*`) with a procedural "Chrome & Amber Shield" 3D splash and `180×90` badge.
  - `[x]` Scrub historical third-party/dump blobs and remap author emails in git pack history (`git filter-repo`), prune merged remote branches, and publish annotated tag `v0.8.0-beta.1`.

---

## Upcoming Milestones

*(Active pre-`1.0.0` deliverables are tracked in the [Path to `1.0.0`](#path-to-100) table and Backlog below.)*

---

## Backlog (Unscheduled)

- **`[ ] PENDING` — Real-Game Telemetry Profiling Pass & Benchmark Pattern Calibration**:
  - **Goal**: Collect empirical per-frame wrapper telemetry across representative verified catalog titles so [Benchmarking & Performance Guide](user-guide/benchmarking.md) and catalog game cards cite measured `lfb_reads` / `lfb_writes`, texture churn rates, polygon-fan usage, and active VSA-100 extension calls rather than static documentation alone. Specifically verify:
    1. Whether any catalog titles perform unrecorded synchronous per-frame color or auxiliary `lfb_read` stalls.
    2. Whether `3dfxVGL.dll` (*Quake III Arena*) or *Messiah* actively emit `FXT1` / `DXT1`–`DXT5` uploads, `grColorCombineExt`, `grStencil*`, or `GR_BUFFER_TEXTUREBUFFER_EXT` calls under the `Voodoo5` profile.
    3. Which catalog titles represent the heaviest real-world stress cases for `tris`, `state`, `tex_churn`, `lfb`, and `lfb_read`.
  - **Before (Prerequisites & Candidate Matrix)**:
    - Build a Release binary (`cmake --build build_release -j$(nproc)`), including Win32 `i686` DLLs (`build_release/win32/bin/`) and DOS `GLIDE2X.OVL` (`build_release/dos/glide2x.ovl`).
    - Use a thermally stable power profile (for example, a pinned balanced boost cap) and uncap wrapper pacing (`GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0`) only when measuring backend ceilings; record any native game-engine frame locks (such as `30 FPS` in *Extreme Assault*) explicitly.
    - Keep all raw telemetry logs and CSV outputs outside the tracked repository (for example, under `/tmp/glide_telemetry_audit/`, never inside `vendor/` or committed to git).
    - Cover 10–12 representative titles across DOS and Win32:
      - *Texture/palette & state churn*: *Blood*, *Shadow Warrior*, *Carmageddon*, *Unreal* (`Voodoo2`), *Diablo II*.
      - *LFB write & readback suspects*: *Motorhead* (`ZRead On` vs. `ZRead Off`), *Redguard* (active gameplay + `Esc` pause book), *Extreme Assault*, *Archimedean Dynasty*, *Tomb Raider*, *Longbow 2*.
      - *Polygon fans, Z-buffer & VSA-100 probes*: *MDK*, *Myth: The Fallen Lords*, *Turok 2*, *Quake III Arena* (`Voodoo5` with `r_ext_compress_textures 1`), *Messiah* (`v1.2` `Voodoo5` `PIXEXT`).
  - **During (Capture Protocol)**:
    - Capture 15–30 seconds of representative active gameplay (plus one menu/HUD screen where applicable) with per-frame CSV telemetry and periodic `[Perf]` log summaries:
      - Set `GLIDE_NG_PERF_LOG=/tmp/glide_telemetry_audit/<slug>_<backend>.csv` (records `draw_calls`, `state_flushes`, `tris_processed`, `tris_drawn`, `lfb_reads`, `lfb_writes`, `lfb_read_bytes`, `lfb_write_bytes`, `tex_uploads`, `tex_upload_bytes`, `pso_builds`, and CPU sub-stage timers `draw_cpu_ms`, `tex_cpu_ms`, `lfb_cpu_ms`, `state_cpu_ms`) alongside `GLIDE_NG_LOG_FILE=/tmp/glide_telemetry_audit/<slug>_<backend>.log` (captures `[Perf]` summaries including `lfb_ms=[rdSync=... rdCopy=... rdConv=... wrStage=... flush=...]`).
      - For DOS titles launched via `tools/glide-dosbox/glide-dosbox`, pass `--debug=1` or export `GLIDE_NG_PERF_LOG` / `GLIDE_NG_LOG_FILE` in the launch command.
      - For VSA-100 and API-pattern verification (*Quake III Arena* on `Voodoo5`, *Messiah*, *MDK*, *Motorhead*, *Redguard*), run a focused framed trace (`GLIDE_NG_LOG_LEVEL=TRACE GLIDE_NG_LOG_CATEGORIES=api,lfb,tex,state,perf GLIDE_NG_TRACE_FRAMES=120-130`) to verify exact entry-point calls (`grLfbReadRegion`, `grLfbLock(READ_ONLY)`, `grDrawPolygonVertexList`, `grColorCombineExt`, `grStencil*`, `grTexDownloadMipMap` formats `FXT1`/`DXT*`, `grTextureBufferExt`).
      - Re-run any title reporting non-zero `lfb_reads` or `wrapper_cpu_ms > 2 ms` across `vulkan`, `opengl_es`, and `software` (`avx2`/`avx512`) to compare real-world backend scaling against `glide_bench`.
  - **After (Aggregation, Doc Updates & Exit Criteria)**:
    - Summarize mean and P95 per-frame metrics from each CSV (`tris_drawn`, `draw_calls`, `state_flushes`, `tex_uploads`, `tex_upload_bytes`, `lfb_reads`, `lfb_writes`, `lfb_read_bytes`, `lfb_write_bytes`, plus `lfb_ms` from `[Perf]` logs) and map each title against the 17 `glide_bench` scenes.
    - Update `docs/user-guide/benchmarking.md` §1 (promoting or correcting any newly verified `lfb_read`, `poly_fan`, `ext_combine`, `texfmt`, `stencil`, or `rtt` mappings) and enrich affected `docs/catalog/games/<slug>/README.md` Performance Notes with measured counts (noting engine caps and testbed hardware).
    - If telemetry uncovers an unexpected wrapper stall (such as elevated `rdSync`, `state_cpu_ms`, or uncached texture decode), open a separate follow-up optimization task rather than mixing code changes into the telemetry documentation commit.
    - Verify `tech-writer` checks pass (link/anchor check, PII scan, voice check) and obtain developer confirmation before marking `[x] DONE` per Policy A.
- **Win32/Wine Borderless Fullscreen (Resolved — Hardware Validation Pending)**: Implemented safe ANSI/Unicode Win32 `WndProc` subclassing during borderless fullscreen (bypassing legacy `WM_GETMINMAXINFO` clamps like *CyberGladiators*' 640×480 cap, swallowing `WM_WINDOWPOSCHANGED`/`WM_DISPLAYCHANGE` to prevent re-entrant `WM_SIZE` crashes like *Unreal*'s `FMemCache` assert, suppressing transient `WM_ACTIVATEAPP`/`WM_KILLFOCUS` fallout during style transitions, clearing undersized pre-fullscreen `ClipCursor` traps, restoring keyboard/DirectSound focus via `SetFocus()`, and inverse-scaling client-space `WM_MOUSE*` coordinates with automatic fallback for relative cursor-warp engines like *Hitman: Codename 47*). Verify interactively on a real Wayland/X11 audio-enabled session before removing from follow-up tracking.
- **Real 3dfx Hardware Cross-Check for *Tomb Raider* Mipmap Atlas Seams (Verified via 86Box SST-1, DOSBox-X SST-1, and 3dfx Glide SDK Specs)**: Cross-checked `LEV1_*.3DF` / `LEVEL1.PHD` mipmap chains against `86Box`'s independent `vid_voodoo_render.c`, DOSBox-X's `voodoo_data.h`, `OpenGlide`, and the official 3dfx Glide 2.4/3.0 Reference Manuals. Confirmed two separate findings: (1) *Tomb Raider*'s Caves snow-floor and snow-bank seams under in-game `Mipmapping` are an inherent consequence of Core Design's zero-gutter `64×64`-in-`256×256` texture atlases (vertices inset only `±0.5` texels of LOD 0, so bilinear filtering at LOD `k ≥ 1` mathematically bleeds `25%–47%` of adjacent dark rock/dirt/vine tiles across tile borders on **every** bilinear TMU, including real SST-1 silicon, 86Box, and DOSBox-X; OpenGlide appeared seamless only because its default `OpenGLid.ini` sets `EnableMipMaps=0`); (2) fixed the 0.5-LOD premature transition in `glide-ng` where `GR_MIPMAP_NEAREST` (`lodBlend = FXFALSE`) previously rounded instead of truncating (`floor(λ)` per Glide 2.4/3.0 manual & `lod >> 8` on SST-1 silicon). Real-card capture cross-check remains welcome as a final visual confirmation.
- `[x]` **OpenGL ES Early-Z W-Buffer Shader Split** (*USER CONFIRMED — 2026-11-27*): Mirrors Vulkan's `-DUSE_WBUFFER_DEPTH` specialization in `OpenGLESShaders.cpp` / `OpenGLESDraw.cpp` with two cached programs (`kGeomProgEarlyZ` for `DISABLE`/`ZBUFFER` omitting `gl_FragDepth`, `kGeomProgWBuf` for `WBUFFER` / `COMPARE_TO_BIAS`) and per-program dirty uniform tracking.
- **Broader Game Compatibility Catalog**: Expand `docs/catalog/games/` as additional commercial DOS and Win32 Glide 2.11 / 2.x / 3.x titles are tested.

---

## Path to `1.0.0`

**Pre-1.0.0 release runway:**

| Milestone | Focus | Key Deliverables |
| :--- | :--- | :--- |
| **`v0.9.6`** *(Released)* | Conformance & Parity Baseline | 76 verified commercial games across DOS, Glide 2.11, Glide 2.x, Glide 3.x, 3dfx MiniGL, and `3dfxVGL.dll` ICD (`76/76` `glide-dosbox`/`glide-wine` recipes, 19 SHA-256 patches); standalone Glide 2.11/2.x/3.x conformance suite; lock-free `BackendManager::GetBackend()`. |
| **`v0.9.7`** *(Active)* | Contract Freeze, CI/TSan, Observatory Demos & Distro Packaging | Stable `glide-ng.ini` schema and `GLIDE_NG_*` / `FX_GLIDE_*` contract freeze; `linux-tsan` ThreadSanitizer CI job and APT retry hardening; *The Amber & Chrome Observatory* 4-chapter showcase anthology (`obs_01_crucible`–`obs_04_celestarium`); native Linux `.deb`, `.rpm`, and Arch/AUR packaging (`packaging/`); `glide-dosbox`/`glide-wine` telemetry and diagnostics tooling. |
| **`v0.9.8`** | Packaging & Telemetry Verification | End-to-end `.deb`/`.rpm`/Arch/AUR packaging verification & release-archive demo inclusion; real-game telemetry profiling pass & benchmark pattern calibration. |
| **`v0.9.9`** | Final Iconic Catalog Expansion & Windows Soak | Final wave of iconic commercial DOS/Win32 titles in `docs/catalog/games/` and extended native Windows 10/11 hardware soak testing across Vulkan, OpenGL 3.3 Core, and Software backends. |
| **`v1.0.0`** | General Availability | Production-ready 1.0 release meeting all graduation criteria below. |

Criteria for graduating from `0.9.x` to `1.0.0`:
1. Full Glide 2.11 (`glide.dll`), Glide 2.x (`glide2x.dll`/`libglide2x.so`), and Glide 3.x (`glide3x.dll`/`libglide3x.so`) ABI coverage verified on real commercial titles.
2. Stable `glide-ng.ini` schema and `GLIDE_NG_*` / `FX_GLIDE_*` configuration contract.
3. Reproducible CI builds and headless multi-backend regression tests (including ASan/UBSan and TSan) across Linux and Win32/Wine targets.
4. Verified release packaging and documented upgrade/compatibility matrix.

---

## Post-1.0.0 (`v1.1.0+`)

Forward-looking platform expansion and transport milestones planned after `v1.0.0`:

- **`[ ] PENDING` — Dual-Mode Batched DOSBox Transport (`GLIDENG_RING_V1`) & Explicit WSI Handshake (`glideng_set_host_surface`)**: Opt-in versioned shared-memory ring-buffer transport on top of `src/dos_ovl/glide2x_ovl.c` with transparent I/O port-`0x600` fallback for unmodified emulators, plus an explicit host-surface handshake API (`glideng_set_host_surface`). Planned for upstreaming to DOSBox-X (with an optional DOSBox-SVN `contrib/` patch), gated on empirical `write_gl()` profiling showing `>= 10%` host CPU overhead.
- **`[ ] PENDING` — ARM64 / NEON Software Rasterizer Backend**: Port `SimdKernels` and rasterizer sharding to AArch64 NEON intrinsics, validated headless via GitHub Actions `ubuntu-24.04-arm` runners and GCP Tau T2A VMs across all Catch2 suites and 302 conformance tests.
- **`[ ] PENDING` — macOS Support (Vulkan / MoltenVK first, native Metal optional)**: Add a Cocoa `CAMetalLayer` host surface in `NativeSurfaceHost` for native macOS DOSBox-X (`libglide2x.dylib`) via Vulkan/MoltenVK, while Wine/CrossOver/Whisky Win32 `.dll` builds leverage MoltenVK automatically; evaluate a native Metal backend only if MoltenVK exhibits material compatibility or performance gaps.
- **`[ ] PENDING` — SIMD `DecodeFxt1` / `DecodeYuyv422`**: Vectorize `DecodeFxt1` and `DecodeYuyv422` in `SimdKernels` on demand if dynamic streaming VSA-100 titles become CPU-bound during texture upload.
