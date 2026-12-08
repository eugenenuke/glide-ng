# Deus Ex (2000 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2000 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3 / `2.56` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` · `800×600` · **`1024×768`** · **`1280×1024`** · `1600×1200` *(Voodoo3 profile; auto-synced to `DeusEx.ini` via `--variant=<res>` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo3` (default — unlocks `1280×1024` / `1600×1200`) · `Voodoo2` (`2.56`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) (`Voodoo2`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Ion Storm's 2000 cyberpunk immersive sim *Deus Ex* runs on Unreal Engine 1 and ships with Epic's native **3dfx Glide 2.x** renderer (`System/GlideDrv.dll` → `glide2x.dll`) alongside Direct3D (`D3DDrv.dll`) and Software (`SoftDrv.dll`). Glide was the reference hardware path for Unreal Engine 1, supporting dual-TMU detail textures (`DetailTextures=True`), reflective marble floors (`ShinySurfaces=True`), volumetric lighting, and smooth lightmaps without the 16-bit texture-compression banding seen on early Direct3D drivers.

Under `glide-ng` with the `Voodoo3` profile, *Deus Ex* runs cleanly at `1024×768` and `1280×1024` across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software with zero LFB reads and full visual parity.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`System/DeusEx.exe` + `System/GlideDrv.dll`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Retail CD (v1.002f / v1.112fm GOTY) and GOG editions all ship `GlideDrv.dll`. Select **"Show all devices" → "3dfx Glide for Windows"** on first run (or set `GameRenderDevice=GlideDrv.GlideRenderDevice` in `DeusEx.ini`). |
| **`System/DeusEx.exe` + `D3DDrv.dll`** | Direct3D 7 | No *(Comparison baseline)* | Selectable via `--variant=d3d` in [`game.sh`](./game.sh) or `./run.sh setup` (`DeusEx.exe -firstrun`). Shows noticeable 16-bit green/blue wall banding compared to Glide. |
| **`System/DeusEx.exe` + `SoftDrv.dll`** | Unreal Software | No *(Comparison baseline)* | Selectable via `--variant=sw` in [`game.sh`](./game.sh). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `System/` next to `DeusEx.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **CD Installer working directory:** Unreal Engine 1's `Setup.exe` resolves `..\Maps\DX.dx` relative to `CWD`. Launch it from **`D:\System`** (`cd /d D:\System && Setup.exe`), otherwise it aborts with `Installer file not found: ..\Maps\DX.dx`.
2. **First-run device wizard:** Unreal Engine 1's `GlideDrv.int` checks `C:\windows\system32` directly for `Autodetect=Glide2X.dll`. When using `glide-wine` (which injects `glide2x.dll` via `WINEPATH`), click **"Show all devices" → "3dfx Glide for Windows" → Next** on first launch. You can re-open the picker anytime via `./run.sh setup` (`DeusEx.exe -firstrun`).
3. **Recommended in-game Display Settings:** World Texture Detail = `High`, Object Texture Detail = `High`, Detail Textures = `On`, Decals = `On`, Texture Color Depth = `16-bit` (native Glide 2.x).

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` launches `Setup.exe` from `D:\System`, and `pre_run()` syncs `DeusEx.ini` resolution and renderer automatically for `--variant=640|800|1024|1280|1600|d3d|sw`.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo3, Linear) at 1024x768 via gamescope:
gamescope -W 1024 -H 768 -F linear --force-grab-cursor -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./DeusEx.exe

# Best Visuals (4x MSAA + Linear at 1280x1024): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq --variant=1280)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo2 (Glide 2.56): swap glide-ng.ini -> glide-ng.voodoo2.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `System/DeusEx.exe`, pick "3dfx Glide for Windows" on first launch, and run `DeusEx.exe`.)*

---

## Visual Progression Gallery

All `glide-ng` captures depict the UNATCO Training Facilities at **`1280×1024`** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside native Direct3D (`D3DDrv.dll`) baselines:

| Main Menu (`1280×1024`, Vulkan) | UNATCO Lobby (`1280×1024`, CPU Software) | UNATCO Lobby (Native Direct3D `D3DDrv.dll`) |
| :---: | :---: | :---: |
| ![Main Menu — Vulkan 1280x1024](./images/menu_vk.jpg)<br>*Main Menu over Live 3D Scene (`1280×1024`, Vulkan)* | ![UNATCO Lobby — CPU Software 1280x1024](./images/lobby_sw.jpg)<br>*Reflective Marble Lobby (`1280×1024`, CPU Software)* | ![UNATCO Lobby — Native Direct3D](./images/lobby_d3d.jpg)<br>*Reflective Marble Lobby (Native `D3DDrv.dll` — 16-bit wall banding)* |

| `glide-ng` Vulkan (`1280×1024`) | `glide-ng` Vulkan HQ (`4× MSAA`) | `glide-ng` OpenGL 3.3 Core (WGL) | Native Direct3D (`D3DDrv.dll`) |
| :---: | :---: | :---: | :---: |
| ![Training — Vulkan 1280x1024](./images/scene_vk.jpg)<br>*Jaime Reyes & Fern Reflection (`1280×1024`, Vulkan)* | ![Training — Vulkan HQ 1280x1024](./images/scene_hq.jpg)<br>*Jaime Reyes & Fern Reflection (`1280×1024`, `4× MSAA`)* | ![Training — OpenGL WGL 1280x1024](./images/scene_gl.jpg)<br>*Jaime Reyes & Fern Reflection (`1280×1024`, OpenGL WGL)* | ![Training — Native Direct3D](./images/scene_d3d.jpg)<br>*Jaime Reyes & Fern Reflection (Native `D3DDrv.dll`)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing & High Resolutions:** [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`Voodoo3`, `msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) pairs cleanly with `--variant=1280` (`1280×1024`) for crisp foliage, HUD text, and reflective floor edges on Vulkan.
- **CPU Software Resolution:** Unreal Engine 1's multi-pass reflective marble surfaces (`ShinySurfaces=True`) and dual-TMU detail textures create heavy overdraw (~`4–6×` full-screen overdraw). On the CPU Software backend, use `640×480` or `800×600` (`--variant=640` / `--variant=800`) rather than `1280×1024` for smooth frame pacing, and avoid `CPU_AFFINITY="0"` so `glide-ng`'s multi-threaded Software `ThreadPool` can use all cores.

---

## Quirks, Known Issues & Controls

- **Installer `..\Maps\DX.dx` Error:** Always run the CD `Setup.exe` from `D:\System` (automated by [`game.sh`](./game.sh)).
- **First-Run Resolution Reset:** The initial first-run wizard writes `FullscreenViewportX=640` / `FullscreenViewportY=480` into `DeusEx.ini`; subsequent launches honor the configured `--variant` resolution (`1024×768`, `1280×1024`, `1600×1200`).
