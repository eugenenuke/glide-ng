# Unreal Tournament (1999 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3 / `2.56` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` · `800×600` · `1024×768` · **`1280×1024`** · `1600×1200` *(Voodoo3 profile; auto-synced to `UnrealTournament.ini` via `--variant=<res>` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | `60 FPS` (`max_fps = 60`, `CPU_AFFINITY="0"` for UE1 v436 `RDTSC` timer stability) |
| **Recommended Card Profile** | `Voodoo3` (default — unlocks `1280×1024` / `1600×1200`) · `Voodoo2` (`2.56`, up to `1024×768`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) (`Voodoo2`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Epic Games and Digital Extremes' 1999 arena shooter *Unreal Tournament* runs on **Unreal Engine 1** and ships with Epic's native **3dfx Glide 2.x** renderer (`System/GlideDrv.dll` → `glide2x.dll`) alongside Direct3D (`D3DDrv.dll`) and Software (`SoftDrv.dll`). Glide delivers multi-TMU detail textures (`DetailTextures=True`), reflective surfaces (`ShinySurfaces=True`), volumetric lighting, dynamic weapon/torch lighting, additive coronas, and smooth lightmaps without early-Direct3D 16-bit texture banding.

Under `glide-ng` with the `Voodoo3` profile at `1280×1024`, *Unreal Tournament* v436 runs at a locked `60.0 FPS` across Vulkan, Vulkan HQ (`4× MSAA`), and OpenGL 3.3 Core (WGL) with zero LFB reads/writes and full visual parity (including the *CityIntro* flythrough and arena deathmatch gameplay).

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`UnrealTournament.exe` (GOTY + Patch v436) + `GlideDrv.dll`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Official v436 patch updates `GlideDrv.dll` stability and supports `640×480` through `1600×1200` on `Voodoo3` (`1024×768` max on `Voodoo2`). `game.sh` sets `[FirstRun] FirstRun=436` to bypass the First-Time Configuration wizard (whose `Autodetect=Glide2X.dll` check does not search `WINEPATH`). |
| `UnrealTournament.exe` (`D3DDrv.dll`) | Direct3D 7 | N/A | Available via `./run.sh --variant=d3d` for side-by-side comparison. |
| `UnrealTournament.exe` (`SoftDrv.dll`) | Native CPU Software | N/A | Available via `./run.sh --variant=soft` for visual reference comparison. |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/unreal-tournament && cd ~/Games/unreal-tournament
glide-wine init --catalog=unreal-tournament \
  --cdimg=/path/to/UT_GOTY_CD1.iso

./run.sh install   # Install to C:\UnrealTournament (skip DirectX / GameSpy)
./run.sh patch     # Apply official v436 patch (confirm CD in D: and C:\UnrealTournament)
./run.sh           # Vulkan 1x, Voodoo3, 1280x1024 (default)
```

Optional overrides:

```bash
./run.sh --preset=hq         # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --gl                # OpenGL 3.3 Core (WGL)
./run.sh --sw --variant=800  # CPU Software Reference at 800x600
./run.sh --variant=1024      # 1024x768 Glide 2.x
./run.sh --variant=1600      # 1600x1200 Glide 2.x (Voodoo3)
./run.sh --variant=soft      # Native UE1 Software renderer baseline
```

### Manual Windows / Wine Setup

1. Install *Unreal Tournament* (GOTY or retail) and apply official Patch **v436**.
2. Copy `win32/glide2x.dll` from the `glide-ng` release archive and [`glide-ng.ini`](./glide-ng.ini) into `UnrealTournament\System\`.
3. In `UnrealTournament\System\UnrealTournament.ini`, set:
   ```ini
   [FirstRun]
   FirstRun=436

   [Engine.Engine]
   GameRenderDevice=GlideDrv.GlideRenderDevice
   RenderDevice=GlideDrv.GlideRenderDevice

   [WinDrv.WindowsClient]
   StartupFullscreen=True
   FullscreenViewportX=1280
   FullscreenViewportY=1024
   ```
4. Under Wine, set `WINEDLLOVERRIDES="glide2x=n"` and pin the process to a single CPU core (`taskset -c 0`) to prevent UE1 v436's multi-core `RDTSC` timing stutter.

---

## Visual Progression Gallery

| Vulkan `1×` (`1280×1024`, Voodoo3) | Vulkan HQ (`4× MSAA`, Linear) |
| :---: | :---: |
| ![Unreal Tournament Vulkan 1x](./gallery/arena_vk.jpg) | ![Unreal Tournament Vulkan HQ 4x MSAA](./gallery/arena_hq.jpg) |
| **OpenGL 3.3 Core (WGL, `1280×1024`)** | **CPU Software Reference (`glide-ng --sw`)** |
| ![Unreal Tournament OpenGL 3.3 Core](./gallery/arena_gl.jpg) | ![Unreal Tournament glide-ng Software](./gallery/arena_sw.jpg) |
| **Native UE1 Software Baseline (`--variant=soft`)** | |
| ![Unreal Tournament Native Software](./gallery/arena_sw_native.jpg) | |

---

## Visual Quality & Performance Tuning

Measured on *Unreal Tournament* GOTY v436 (`1280×1024`, `Voodoo3`, `max_fps = 60`, `CPU_AFFINITY="0"`):

| Backend | Preset / Mode | p50 FPS | p50 / p99 Frame | Avg Wrapper CPU | LFB R/W | Notes |
| :--- | :--- | ---: | :---: | ---: | :---: | :--- |
| **Vulkan (`1×`)** | `glide-ng.ini` | **60.0** | `16.68 / 16.78 ms` | `1.67 ms` | `0 / 0` | Locked 60 FPS, `0 CRIT`, crisp detail textures & dynamic lighting |
| **Vulkan HQ (`4× MSAA`)** | `glide-ng.hq.ini` | **60.0** | `16.68 / 16.75 ms` | `1.57 ms` | `0 / 0` | Smooth anti-aliased silhouettes and translucent HUD |
| **OpenGL 3.3 Core (WGL)** | `--gl` | **59.9** | `16.68 / 16.80 ms` | `1.17 ms` | `0 / 0` | Full visual parity; `0 WARN` |
| **Software (`AVX-512`)** | `--sw` | `7.3` *(pinned)* | `134.6 / 255.6 ms` | `121.4 ms` | `0 / 0` | `CPU_AFFINITY="0"` pins `ThreadPool` workers to 1 core; use `--variant=640` or `800` on Software |

---

## Quirks, Known Issues & Controls

- **Multi-TMU Palette Broadcast:** `GlideDrv.dll` maintains a single global palette cache across `GR_TMU0` and `GR_TMU1`, relying on authentic 3dfx `cvg`/`h3` `grTexDownloadTable` hardware broadcast (`SST_CHIP(hw, 0xE)`). `glide-ng` broadcasts `grTexDownloadTable` / `grTexDownloadTablePartial` across both TMUs so *CityIntro* skyboxes, signage, and skyscrapers retain accurate palettes across frames.
- **CPU Affinity & Software Tradeoff:** `CPU_AFFINITY="0"` is required for smooth UE1 v436 `RDTSC` frame pacing on modern multi-core CPUs (unpinning boosts CPU Software to `59 FPS` at `1280×1024`, but triggers UE1's own `RDTSC` timer stutter). Leave `DEFAULT_GAMESCOPE=""` so UE1's `GetCursorPos`/`SetCursorPos` mouselook works natively.
- **Controls:** Standard FPS (`W`/`A`/`S`/`D` + mouse, `LMB`/`RMB` primary/alt fire, `1`–`0` weapons, `Esc` menu).
