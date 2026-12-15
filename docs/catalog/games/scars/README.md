# S.C.A.R.S. (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (ScarsFX.exe → glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` · **`800×600`** *(maximum Glide resolution; selected automatically on Voodoo2 / configurable in-game)* |
| **Frame Pacing** | `60 FPS` menu / `30 FPS` race *(internal engine race lock; `max_fps = 60`)* |
| **Recommended Card Profile** | `Voodoo2` (dual-TMU two-pass trilinear mipmapping) |
| **Verified Backends** | Vulkan · Software (AVX2 / AVX-512 / Scalar) *(OpenGL 3.3 Core WGL currently unsupported — see Backend Notes)* |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Vivid Image and Ubi Soft's 1998 futuristic combat racer *S.C.A.R.S.* (*Super Computer Animal Racing Simulator*) pairs animal-styled armoured buggies with winding temple, jungle, and sci-fi tracks, Redbook CD-Audio music, and a dedicated **3dfx Glide 2.x** executable (`ScarsFX.exe` → `glide2x.dll`) alongside a Direct3D executable (`SCARSD3D.EXE`).

The Glide renderer exercises two-TMU trilinear filtering (`GR_TEXTURECOMBINE_TRILINEAR_ODD` with split `EVEN`/`ODD` mipmaps across TMU0 and TMU1), default `GR_HINT_STWHINT=0` TMU1 UV sharing (`GR_STWHINT_ST_DIFF_TMU1` clear), `GR_DEPTHBUFFER_ZBUFFER` (`GR_CMP_GEQUAL`), and table fog (`GR_FOG_WITH_TABLE`). Under `glide-ng` with the `Voodoo2` profile, Vulkan, Vulkan HQ (`4× MSAA`), and CPU Software all run with **zero warnings and zero critical errors**, preserving the iconic blue wireframe world-generation intro, animated torches, tunnels, Aztec stone structures, and HUD cleanly at `800×600`.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`ScarsFX.exe`** *(with official 3dfx patch)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Patched `ScarsFX.exe` (`SCARS_FX_patch.rar`) resolves retail Glide stability issues. Requires CD mounted for disc check and 11 Redbook audio tracks. |
| `SCARSD3D.EXE` | Direct3D 5/6 | N/A | Selectable via `./run.sh --variant=d3d` (`d7vk` when configured, else WineD3D); substantially slower than the native Glide path under Wine. |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/scars && cd ~/Games/scars
glide-wine init --catalog=scars \
  --game-media-dir="/path/to/S.C.A.R.S."

./run.sh install   # Unattended: extracts SCARS/ from SCARS.img, applies SCARS_FX_patch.rar, seeds App Paths
./run.sh           # Mounts SCARS.ccd via CDEmu and launches ScarsFX.exe at 800x600 (Vulkan, Voodoo2)
```

Optional overrides:

```bash
./run.sh --preset=hq    # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --sw           # CPU Software Reference (AVX2 / AVX-512)
./run.sh --variant=d3d  # Native Direct3D comparison (SCARSD3D.EXE)
```

### Manual Windows / Wine Setup

1. Copy the `SCARS\` directory from the retail CD into `C:\Games\SCARS\` and apply the official 3dfx patch (`ScarsFX.exe`).
2. Register `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\Scars.exe` pointing to `C:\Games\SCARS\ScarsFX.exe` (`Path = C:\Games\SCARS`).
3. Keep the retail CD (or mixed-mode CloneCD `.ccd`/`.img`/`.sub` image via CDEmu) mounted for the disc check and Redbook CD-Audio soundtrack.
4. Copy `glide-ng`'s `glide2x.dll` and [`glide-ng.ini`](./glide-ng.ini) into `C:\Games\SCARS\`.

---

## Visual Progression Gallery

| Vulkan (`800×600`) — Aztec Approach | Vulkan (`800×600`) — Aztec Tunnel |
| :---: | :---: |
| ![Vulkan Aztec Approach](./screenshots/aztec_vk.jpg) | ![Vulkan Aztec Tunnel](./screenshots/tunnel_vk.jpg) |

| Vulkan HQ (`4× MSAA`) — Wireframe World Generation | Vulkan HQ (`4× MSAA`) — Valley Track |
| :---: | :---: |
| ![Vulkan HQ Wireframe](./screenshots/wireframe_hq.jpg) | ![Vulkan HQ Valley Track](./screenshots/track_hq.jpg) |

| Software (`800×600`) — Start Countdown | Software (`800×600`) — Aztec Stone Head |
| :---: | :---: |
| ![Software Start Countdown](./screenshots/countdown_sw.jpg) | ![Software Aztec Stone Head](./screenshots/stonehead_sw.jpg) |

---

## Visual Quality & Performance Tuning

| Preset / Backend | Target Use | Notes |
| :--- | :--- | :--- |
| **`glide-ng.ini` (Vulkan, `Voodoo2`)** | Default `800×600` play | Crisp two-TMU trilinear filtering, animated torches, tunnels, and zero warnings at the engine's locked 30 FPS race / 60 FPS menu cadence. |
| **`glide-ng.hq.ini` (Vulkan, `4× MSAA` + Linear)** | High-quality GPU play | Adds `4× MSAA`, linear presentation scaling, and `no_dither_sub = true` while maintaining the engine's locked 30/60 FPS cadence. |
| **`glide-ng.software.ini` (CPU Software)** | Pixel-exact reference | Matches Vulkan across the blue wireframe world-generation intro, countdown lights, stone head, and racing at the engine's locked 30/60 FPS cadence. |

---

## Quirks, Known Issues & Controls

- **Maximum Glide Resolution (`800×600`):** `ScarsFX.exe` tops out at `800×600` on Voodoo2 (`640×480` on 1-TMU Voodoo1). Higher resolutions are not exposed by the Glide executable.
- **OpenGL 3.3 Core (WGL) Unsupported:** Hangs after the opening logo because `ScarsFX.exe` opens Glide (`grSstWinOpen`) on its main thread and then renders from a worker thread while the WGL context remains current on the opening thread (`wglMakeCurrent` returns `ERROR_BUSY`). Use **Vulkan** or **Software** instead.
- **Redbook CD-Audio & Disc Check:** The game requires the retail disc (or mixed-mode CloneCD `.ccd`/`.img`/`.sub` image mounted via CDEmu) for both the startup disc check and its 11-track Redbook CD-Audio soundtrack.
- **Direct3D Variant (`--variant=d3d`):** `SCARSD3D.EXE` is available for native Direct3D comparison but runs noticeably slower than the Glide path under Wine.

