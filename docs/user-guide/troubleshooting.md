# Troubleshooting Guide

Practical steps for diagnosing startup, windowing, input, timing, visual, and performance issues in `glide-ng`.

This guide is organized into two cross-referenced parts: **[Common Symptoms](#2-common-symptoms)** maps observed failures to one or more reusable fixes, and **[Solutions Toolbox](#3-solutions-toolbox)** provides exact configuration snippets and guidance on when to apply or avoid each option.

---

## 1. Verify the Active Configuration First

Every `glide-ng` session writes a startup banner to `glide-ng.log` (or `stdout` when `GLIDE_NG_LOG_CONSOLE=1`). Inspect it first to confirm:
- Which library binary and build were loaded (`Wrapper Build: ...` and `Loaded Module: ...`).
- Whether the global user INI and per-game `glide-ng.ini` were found and loaded (and whether any unrecognized keys emitted `[WARN]`).
- Active backend (`vulkan`, `opengl_es`, `software`), emulated card model, reported API version, and frame-pacing settings (`vsync`, `max_fps`).

Quick sanity check using the bundled diagnostic tools:

```bash
# Linux
GLIDE_NG_LOG_CONSOLE=1 ./build_release/bin/glide2_info -v --probe

# Win32 / Wine
WINEDLLOVERRIDES="glide2x=n" GLIDE_NG_LOG_CONSOLE=1 wine ./glide2_info.exe -v --probe
```

---

## 2. Common Symptoms

### 2.1 Startup, Installers & Crashes

| Symptom | Likely Cause | Solutions |
| :--- | :--- | :--- |
| Game ignores `glide-ng`, falls back to software, and creates no `glide-ng.log` | Missing DLL in game folder, missing `WINEDLLOVERRIDES`, or wrong Glide ABI (`glide.dll` vs. `glide2x.dll` vs. `glide3x.dll`) | Confirm `glide*.dll` sits beside the `.exe`, pass `WINEDLLOVERRIDES="glide,glide2x,glide3x=n"`, and check imports with `i686-w64-mingw32-objdump -p game.exe \| grep "DLL Name:"`. |
| `SETUP.EXE` or patch `.exe` aborts with `winevdm.exe` / `"krnl386.exe16" failed to initialize` (`c0000005`) | 16-bit Win16 installer running under Wine 10 `win64` WoW64 mode (*NASCAR Racing 3*, *Outlaws*, *Jane's Longbow 2*) | **[S8](#s8-16-bit-installers-wow64-workarounds--audio-cds)** |
| Retail executable hangs on launch with `wow64_NtSetLdtEntries: stub` and no window | SecuROM v1 (`Cms16.dll`) 16-bit LDT disc-check thunk on Wine WoW64 (*Turok 2*) | **[S8](#s8-16-bit-installers-wow64-workarounds--audio-cds)** |
| Immediate crash on modern >2 GB RAM, privileged `IN`/`OUT` I/O port fault, or Wine `TerminateThread` / MCI / WAIL32 audio deadlock | Upstream 1990s executable bug (*Time Warriors*, *Longbow 2*, *NFS II SE* / *NFS III*, *MechWarrior 2*, *Messiah*) | **[S9](#s9-catalog-binary-compatibility-patches)** |
| `glide-ng.log` reports Vulkan init failure or missing `vulkan-1.dll` under 32-bit Wine | Missing 32-bit Vulkan ICD package on the host Linux distro | **[S10](#s10-multi-gpu-32-bit-vulkan-icd--backend-selection)** |
| `gamescope` aborts immediately (`vkGetPhysicalDeviceFormatProperties2` / `protocol error 7`) when Lutris forces NVIDIA GPU | Lutris exported NVIDIA ICD env vars into `gamescope` itself on a hybrid AMD+NVIDIA Wayland laptop | **[S10](#s10-multi-gpu-32-bit-vulkan-icd--backend-selection)** |

### 2.2 Fullscreen, Windowing & Display Mode Transitions

| Symptom | Likely Cause | Solutions |
| :--- | :--- | :--- |
| Stretched aspect ratio, clipped bottom border, or misaligned 2D menu click hitboxes | Desktop / Gamescope size does not match the game's 2D menu or 3D resolution (*NASCAR Racing 3* `800×600` menu vs. `1024×768` driving, *CyberGladiators*) | **[S1](#s1-gamescope--wine-virtual-desktop-sizing)** |
| Black screen, frozen frame, or crash when returning from Glide to 2D DirectDraw menus/FMVs | Host `HWND` pixel-format/surface contention between DirectDraw and Vulkan/WGL (*Myth*, *Motorhead*, *MechWarrior 2*, *Outlaws*) | **[S2](#s2-win32-presentation-overlay-isolation)**, **[S3](#s3-orthogonal-directdraw-wrappers)** |
| Blurry UI fonts or swapchain stuck at `640×480` after an `.mve` / DirectDraw cutscene | Video player called `IDirectDraw::SetDisplayMode(640, 480)` without calling `RestoreDisplayMode()` on exit (*Messiah*) | **[S4](#s4-stuck-win32-display-mode-recovery)** |
| Cursor escapes to a second monitor in fullscreen on a pure-Glide Win32 title without Gamescope | Owned `GlideNGPresentOverlay` isolation decouples XWayland pointer confinement from the host window (*NFS: Porsche Unleashed*) | **[S1](#s1-gamescope--wine-virtual-desktop-sizing)**, **[S2](#s2-win32-presentation-overlay-isolation)** |
| Flickering or blank framebuffer on redundant `grSstWinOpen` | Title opens a second Glide context without closing the first | Enable `FX_GLIDE_IGNORE_REOPEN=1` (or `[glide] ignore_reopen = true`). |
| Standalone Linux SDL2 demo misbehaves on Wayland or RDP | Compositor or remote-display surface quirk | Run with `SDL_VIDEODRIVER=x11` (XWayland) or `GLIDE_NG_HEADLESS=1` for off-screen capture. |

### 2.3 Mouse & Input

| Symptom | Likely Cause | Solutions |
| :--- | :--- | :--- |
| Crazy, spinning, or unilateral mouse/touchpad camera look inside Gamescope | Relative pointer motion is not grabbed by the nested Gamescope XWayland compositor (*Unreal*, *Messiah*, *Outlaws*) | **[S5](#s5-gamescope-relative-cursor-grab)** |
| Mouse escapes to an adjacent monitor in fullscreen | Unconfined multi-monitor pointer | **[S1](#s1-gamescope--wine-virtual-desktop-sizing)**, **[S2](#s2-win32-presentation-overlay-isolation)** |
| Clicking a 2D menu item activates a different button higher/lower on screen | 2D menu runs at a smaller hardcoded resolution than the Gamescope canvas (*NASCAR Racing 3*) | **[S1](#s1-gamescope--wine-virtual-desktop-sizing)** |

### 2.4 Frame Pacing, Speed, Multi-Core & Audio

| Symptom | Likely Cause | Solutions |
| :--- | :--- | :--- |
| Hyper-speed gameplay, runaway pause cameras, or stuck screen tints at 300–1200 FPS | Legacy `GetTickCount()` / per-frame game timers starve or overflow at sub-millisecond frame times (*Outlaws* stuck red damage flash, *NFS II SE* pause orbit) | **[S6](#s6-frame-rate-capping--vsync-hygiene)** |
| Frame rate drops to 30 FPS or stutters under Vulkan VSync on a 60 Hz display | Dual limiter: strict FIFO VSync colliding with `max_fps = 60` misses the 16.6 ms refresh boundary | **[S6](#s6-frame-rate-capping--vsync-hygiene)** |
| Multi-core timing glitches, audio crackle, or physics race conditions | Legacy Win9x engine assumes a single CPU core (*Need for Speed* series, older Win9x titles) | **[S7](#s7-single-core-cpu-affinity)** |
| Missing Redbook CD music or `FAILURE TO READ FROM AUDIO CD` errors under Wine | Audio disc not mounted raw via CDEmu, or Wine `mcicda.dll` `MCI_FROM` resume quirk (*Messiah*, *Turok 2*) | **[S8](#s8-16-bit-installers-wow64-workarounds--audio-cds)**, **[S9](#s9-catalog-binary-compatibility-patches)** |

### 2.5 Visuals, Resolutions & Performance

| Symptom | Likely Cause | Solutions |
| :--- | :--- | :--- |
| 1996–1997 Voodoo Graphics (SST-1) title looks too dark | Original SST-1 hardware defaulted RAMDAC gamma to `1.7` (`1.3` on Voodoo2); `glide-ng` defaults to linear `1.0` | Set `[glide] gamma = 1.7` in `glide-ng.ini` or pass `SST_GAMMA=1.7` (`SSTV2_GAMMA=1.3` for Voodoo2 titles). |
| High resolutions (`1024×768+`) or VSA-100 extensions (`PIXEXT`, `COMBINE`, `TEXFMT`) missing, or wrong driver cached after switching backends/cards | Default `Voodoo2` profile caps single-board resolution at `800×600` and omits VSA-100 extensions; game cached old `GR_HARDWARE` string (*Turok 2* `data/config.ned`) | **[S11](#s11-emulated-card-profiles-global-user-ini--sticky-driver-caches)** |
| Vertical/horizontal seam lines on 2D Build Engine sprites under MSAA | Build Engine sprite quads assume 1× coverage (*Blood*, *Shadow Warrior*) | Keep `[display] msaa = 1` in `glide-ng.ini`. |
| CPU Software backend runs slowly at `1280×1024` with `4×` AA | `--preset=hq --sw` inherits `msaa = 4` (5.2M CPU samples/frame) on top of trilinear filtering | Drop CPU AA (`GLIDE_NG_MSAA=1` or `[software] aa = none`), lower resolution, or enable `[software] simd = avx512` on AVX-512 CPUs. |

---

## 3. Solutions Toolbox

### S1. Gamescope & Wine Virtual Desktop Sizing

Run Win32 Glide titles inside a matched **`gamescope`** output or Wine virtual desktop so aspect ratio, scaling, and 2D menu cursor hitboxes align 1:1.

```bash
# Via glide-wine (recommended — matches resolution automatically per --variant)
./run.sh --preset=hq --gamescope=800x600

# Standalone Wine virtual desktop
WINEDLLOVERRIDES="glide2x=n" GLIDE_NG_FULLSCREEN=1 \
  wine explorer /desktop=Game,800x600 ./game.exe
```

- **When to use:** Always match the Gamescope/desktop size to the resolution configured in-game. When a title has a hardcoded 2D menu resolution (e.g., *NASCAR Racing 3*'s `800×600` menu), keep Gamescope at `800x600` rather than `1024x768` so menu clicks do not shift vertically.

### S2. Win32 Presentation Overlay Isolation

By default (`[display] win32_overlay = true`), `glide-ng` isolates Vulkan (`VK_KHR_win32_surface`) and WGL presentation onto a transient owned `WS_POPUP` overlay (`GlideNGPresentOverlay`) so the host `HWND` pixel format and DirectDraw state remain untouched across `grSstWinClose()`.

```ini
[display]
# Default (true): required for hybrid DirectDraw + Glide titles (Myth, Outlaws, Messiah, Motorhead)
# Set false only for pure-Glide titles needing native multi-monitor XWayland cursor confinement without Gamescope
win32_overlay = false
```

Environment override: `GLIDE_NG_WIN32_OVERLAY=0` (disable) or `GLIDE_NG_WIN32_OVERLAY=1` (enable).

- **When to disable:** Pure-Glide Win32 titles run directly on multi-monitor XWayland without `gamescope` (e.g., *Need for Speed: Porsche Unleashed*). Leave enabled (`true`) for any title that mixes DirectDraw menus/videos with Glide.

### S3. Orthogonal DirectDraw Wrappers

When a game's 2D DirectDraw menus, briefings, or FMVs misbehave under Wine's built-in `ddraw.dll` (blank screens, palette corruption, alt-tab hangs), pair an independent DirectDraw wrapper alongside `glide-ng` without touching the game directory:

```bash
# Via glide-wine (available: builtin, cnc-ddraw, dgvoodoo, dxwrapper, ddrawcompat)
./run.sh --preset=hq --ddraw=cnc-ddraw
```

Or persist `DEFAULT_DDRAW="cnc-ddraw"` in the game's `game.sh` (with optional per-game `ddraw.ini` in the game directory).

### S4. Stuck Win32 Display-Mode Recovery

Some DirectDraw video players (such as Interplay's `Mmac3.dll` in *Messiah*) call `IDirectDraw::SetDisplayMode(640, 480, 16)` and exit without calling `RestoreDisplayMode()`, leaving subsequent Glide sessions pinned to a blurry `640×480` swapchain.

```ini
[display]
win32_restore_display_mode = true
```

Environment override: `GLIDE_NG_WIN32_RESTORE_DISPLAY_MODE=1`.

- **When to use:** Opt-in (`false` by default). Enable when a higher-resolution Glide game (`800×600`–`1600×1200`) stays stuck at `640×480` after playing an in-game DirectDraw cutscene.

### S5. Gamescope Relative Cursor Grab

Games that read relative mouse deltas inside `gamescope` on Wayland/XWayland (*Unreal*, *Messiah*, *Outlaws*) can spin uncontrollably or only turn in one direction on touchpads unless `gamescope` explicitly grabs the pointer:

```bash
# In game.sh (glide-wine)
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")
```

### S6. Frame Rate Capping & VSync Hygiene

```ini
[display]
# Cap frame rate for games with high-FPS timer/physics bugs (e.g. Outlaws = 60, NFS II SE = 30)
max_fps = 60

# Avoid pairing strict FIFO VSync with max_fps = 60:
# Option A (VSync only): vsync = true, max_fps = 0
# Option B (Cap only):   vsync = false, max_fps = 60
```

- On Wayland, `vsync = true` prefers `VK_PRESENT_MODE_MAILBOX_KHR` automatically; avoid `GLIDE_NG_VSYNC=fifo` unless strict tearing prevention is specifically required.
- For titles with an internal engine cap (e.g., *Diablo II* 25 FPS, *MDK* / *Myth* / *NASCAR Racing 3* 30 FPS), do not set `max_fps` to the exact same tick rate — dual limiters introduce frame-pacing jitter.

### S7. Single-Core CPU Affinity

Pinning a legacy Win9x executable to one CPU core eliminates multi-core race conditions, timer drift, and audio stutter:

```bash
# In game.sh (glide-wine)
CPU_AFFINITY="0"

# Or ad-hoc on Linux / Wine
taskset -c 0 wine ./game.exe
```

### S8. 16-Bit Installers, WoW64 Workarounds & Audio CDs

Wine 10's `win64` WoW64 mode cannot execute 16-bit `krnl386.exe16` binaries (`winevdm.exe`) or 16-bit LDT thunks (`SecuROM` v1 `Cms16.dll`):

- **Uncompressed CD payloads & InstallShield 5 cabs:** Copy uncompressed folders directly from the mounted disc (*NASCAR Racing 3* `nr3/`, *Outlaws* `OUTLAWS/`) or unpack `data1.cab` host-side with `unshield` (*Turok 2*, *Messiah* v1.2) — already automated in catalog `game.sh` recipes.
- **Pure 16-bit installers with no host unpack path:** Switch `DEFAULT_RUNNER` in `game.sh` (or pass `--runner=wine-ge-8-26`) to a 32-bit Wine build (used by *Jane's Longbow 2*).
- **Two-disc & Redbook Audio CD titles:** Set `CDIMG_INSTALL` for the data install disc and `CDIMG` for the raw Redbook Audio CD2 mounted via CDEmu (`glide-wine` automatically attaches audio-only `.cue`/`.ccd` images to `D::` without attempting an ISO9660 mount).

### S9. Catalog Binary Compatibility Patches

For upstream executable bugs that cannot be worked around inside `glide*.dll` (signed RAM overflow, privileged I/O port writes, Wine `TerminateThread` deadlocks, `MCI_FROM` audio CD resume flags, WAIL32 timer loops), apply the title's SHA-256-verified patch spec:

```bash
python3 scripts/apply_catalog_patch.py --list
python3 scripts/apply_catalog_patch.py --check <slug>/<patch-name> /path/to/GAME.EXE
python3 scripts/apply_catalog_patch.py <slug>/<patch-name> /path/to/GAME.EXE
```

In `glide-wine`, declare `BINARY_PATCHES=("<slug>/<patch-name>")` in `game.sh` so `./run.sh patch` applies and verifies it automatically (preserving a `<exe>.orig` backup for `--revert`).

### S10. Multi-GPU, 32-Bit Vulkan ICD & Backend Selection

- **Missing 32-bit Vulkan ICD under Wine:** Install the distro's 32-bit driver (`mesa-vulkan-drivers:i386` on Debian/Ubuntu; `lib32-vulkan-radeon`, `lib32-vulkan-intel`, or `lib32-nvidia-utils` on Arch), or switch temporarily to `GLIDE_NG_BACKEND=opengl_es` (WGL) or `GLIDE_NG_BACKEND=software`.
- **Hybrid AMD + NVIDIA laptops with Gamescope / Lutris:** Keep `gamescope` itself on the display-driving integrated GPU (leave Lutris's GPU selector on **Default / AMD**) and target the discrete GPU only for `glide-ng` via `--gpu=discrete` (`GLIDE_NG_GPU=discrete`). Forcing NVIDIA globally into `gamescope`'s outer environment can trigger Wayland DRM-modifier aborts before the game starts.

### S11. Emulated Card Profiles, Global User INI & Sticky Driver Caches

- **Unlocking higher resolutions & VSA-100 features:** The default `Voodoo2` (`3.03` / `2.56`) profile caps single-board resolution at `800×600` and hides VSA-100 extensions. Set `[hardware] card_model = Voodoo3` to unlock `1024×768`–`1600×1200` and 16 MB VRAM (*Turok 2*), or `card_model = Voodoo5` for `PIXEXT` 4× FSAA / `COMBINE` / `TEXFMT` (*Messiah*, VSA-100 demos).
- **Sticky game driver caches:** Some titles cache the exact `GR_HARDWARE` string on disk (e.g., *Turok 2* `data/config.ned`) and fail to re-probe when switching backends or card models. Truncate the cache file (`: > data/config.ned`, automated in `turok-2/game.sh`'s `pre_run()`) when switching profiles.
- **Machine-wide personal defaults:** Put preferences such as `[glide] no_splash = true` or `[software] simd = avx512` in `~/.config/glide-ng/glide-ng.ini` (Linux/DOSBox/Wine via `glide-wine`) or `%APPDATA%\glide-ng\glide-ng.ini` (Windows). Per-game `glide-ng.ini` files still override any key selectively.

---

## 4. Diagnostic Recipes

### Cross-Backend Visual Bisection

Because all three backends share `GlideWrapperCore` and `Software` serves as a bit-exact reference rasterizer, switching backends isolates bugs immediately:

```bash
# Compare the same frame across all three backends
for be in software vulkan opengl_es; do
  GLIDE_NG_BACKEND=$be FX_GLIDE_SNAPSHOT="/tmp/snap_${be}.ppm@10" <game_command>
done
```

- **Bug appears on all three backends**: Likely in the frontend (`src/glide2/` or `src/glide3/`), `TextureManager`, `VertexLayout`, or card/version configuration.
- **Bug appears only on Vulkan or OpenGL ES (correct on Software)**: Backend-specific shader, pipeline state, blending, or LFB overlay divergence.

### Targeted Frame Tracing Without Huge Logs

Capture `TRACE`-level API and LFB calls only for the exact frames where a glitch occurs (`GLIDE_NG_TRACE_FRAMES` gates both `DEBUG` and `TRACE` outside the window):

```bash
GLIDE_NG_LOG_LEVEL=trace \
  GLIDE_NG_LOG_CATEGORIES=api,lfb,tex,state \
  GLIDE_NG_TRACE_FRAMES=120-125 \
  GLIDE_NG_LOG_FILE=/tmp/glide_trace.log \
  <game_command>
```

### Bottleneck Diagnosis (`wrapper_cpu_ms` vs. `app_cpu_ms`)

Enable per-frame CSV telemetry to separate game/emulator overhead from wrapper rendering cost:

```bash
GLIDE_NG_PERF_LOG=/tmp/perf.csv GLIDE_NG_HUD=fps,frametimes,drawcalls,lfb <game_command>
```

Inspect the CSV columns:
- High `app_cpu_ms` with low `wrapper_cpu_ms`: Bottleneck is in the game engine or DOSBox/Wine CPU emulation.
- High `tex_cpu_ms` / `tex_uploads`: Texture upload or palette-churn workload; verify with `GLIDE_NG_LOG_CATEGORIES=tex` + `--trace=<frames>`.
- High `lfb_reads` / `lfb_cpu_ms` on Vulkan/GLES: Game performs synchronous framebuffer readbacks; test `GLIDE_NG_BACKEND=software` (`GLIDE_NG_SW_SIMD=avx512` on AVX-512 CPUs) to avoid PCIe readback stalls.
- High `pso_builds` on early frames: One-time Vulkan pipeline compilation; verify `.glide-ng-vkcache.bin` is writable so subsequent runs reuse cached pipelines.
- High `cap_sleep_ms`: Frame rate is being intentionally paced by `max_fps`.

---

## 5. Still Stuck? Filing a Bug Report

If the checks above do not resolve the issue, see the **[Reporting Bugs & Compatibility Issues Guide](reporting-bugs.md)** for exact instructions on collecting `glide-ng.log`, backend comparison screenshots, hang backtraces, or scoped frame traces before opening a GitHub issue.
