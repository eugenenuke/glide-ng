# Die by the Sword (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** (`Res=7`, `High Resolution` max in-game mode) |
| **Frame Pacing** | `60 FPS` menus · ~`18–20 Hz` in-game *(native VSIM engine tick cap)* |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Treyarch and Interplay's 1998 physics-driven sword-fighting action game *Die by the Sword* ships a unified Win32 binary (`windie.exe`) that loads modular renderer plugins via `rlapi.dll`: **3dfx Glide 2.x** (`rl3dfx.dll` → `glide2x.dll`), **Direct3D** (`rld3d.dll`), and built-in CPU software rendering (`none`). In Glide 2.x mode, the game renders dynamic character shadows, bilinear-filtered dungeon stonework, translucent subtitle/menu banners, and LFB-composited 2D menus at `640×480`.

Under `glide-ng` with `Voodoo2` (`2.56`), *Die by the Sword* v1.04 runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, matching the native Direct3D renderer's lighting, character shadows, and gothic UI chrome with clean `grGlideShutdown` teardown.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`windie.exe` v1.04** *(`rl3dfx.dll`)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Selected via `HKCU\Software\Treyarch\Die By The Sword\1.0\RL_DLL_NAME = rl3dfx.dll`. Requires Wine `win98` mode (`windie.exe` disables 3D hardware on Windows NT/XP). |
| **`windie.exe` v1.04** *(`rld3d.dll`)* | Direct3D 5 | No *(Comparison baseline)* | Launchable via `--variant=d3d`. |
| **`windie.exe` v1.04** *(`none`)* | DirectDraw (CPU) | No *(Comparison baseline)* | Built-in low-res software mode (`--variant=sw_native`). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Games\DieByTheSword\` next to `windie.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Uncompressed CD Payload:** The entire game lives uncompressed under `D:\die\`; copy `D:\die\*` directly into `C:\Games\DieByTheSword\` with writable permissions, delete `reg32a.exe` to suppress the Interplay online registration nag, and apply the v1.04 `windie.exe` patch.
2. **Required `win98` Mode:** Keep `HKCU\Software\Wine\Version = win98` — `windie.exe` calls `IsWindowsNT()` (`0x45d2f0`) and skips 3D hardware initialization completely if Wine reports Windows NT/XP.
3. **Renderer Registry Keys:** Under `HKCU\Software\Treyarch\Die By The Sword\1.0`, set `RL_DLL_NAME = rl3dfx.dll` (must fit in a 32-byte buffer; use bare filename, not full path) and `Select Hardware Message = n` to skip the startup picker (`./run.sh config` clears it to re-open the picker).

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` copies `D:\die\*`, removes `reg32a.exe`, applies the v1.04 `windie.exe`, and configures `win98` + `rl3dfx.dll` automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear) at 640x480 via gamescope:
gamescope -W 640 -H 480 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./windie.exe"

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --preset=software)
# Re-open the 3D Hardware Picker: ./run.sh config
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `windie.exe` and launch directly.)*

---

## Visual Progression Gallery

All captures depict the `640×480` Main Menu and Training Grounds across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the native Direct3D renderer baseline (`rld3d.dll`):

| Main Menu (`640×480`, Vulkan HQ) | Training Grounds (`640×480`, Vulkan) | Training Grounds (`640×480`, Native Direct3D) |
| :---: | :---: | :---: |
| ![Main Menu — Vulkan HQ 640x480](./images/menu_hq.jpg)<br>*Main Menu (`640×480`, `4× MSAA`)* | ![Training Grounds — Vulkan 640x480](./images/training_vk.jpg)<br>*Training Grounds (`640×480`, Vulkan)* | ![Training Grounds — Native Direct3D 640x480](./images/training_d3d.jpg)<br>*Training Grounds (Native Direct3D baseline)* |

| Training Grounds (`640×480`, Vulkan HQ `4× MSAA`) | Training Grounds (`640×480`, OpenGL WGL) | Training Grounds (`640×480`, CPU Software) |
| :---: | :---: | :---: |
| ![Training Grounds — Vulkan HQ 640x480](./images/training_hq.jpg)<br>*Training Grounds (`640×480`, `4× MSAA`)* | ![Training Grounds — OpenGL WGL 640x480](./images/training_gl.jpg)<br>*Training Grounds (`640×480`, OpenGL WGL)* | ![Training Grounds — CPU Software 640x480](./images/training_sw.jpg)<br>*Training Grounds (`640×480`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** Because *Die by the Sword* caps in-game output at `640×480`, [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) cleans up Enric's sword/armor silhouette and dungeon geometry edges on Vulkan.

---

## Quirks, Known Issues & Controls

- **Native ~18–20 Hz In-Game Frame Cap (Unrelated to `glide-ng`):** While 2D menus run at full `60 FPS`, *Die by the Sword*'s in-game VSIM physics/animation loop natively paces frames at ~`50–55 ms` (~`18–20 FPS`) regardless of renderer.
- **DirectSound Audio Stutter Under Wine (Unrelated to `glide-ng`):** The retail 1998 `DSOUND.dll` streaming loop exhibits audio stuttering under Wine across all renderers (including built-in CPU software mode and Direct3D); this is a Wine/DirectSound compatibility quirk independent of `glide-ng`.
- **Windows NT/XP Hardware Lockout:** Do not switch the Wine prefix to `winxp` or newer — `windie.exe` checks `IsWindowsNT()` and silently forces low-res software rendering.
