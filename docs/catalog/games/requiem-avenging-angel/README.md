# Requiem: Avenging Angel (1999 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3) |
| **Glide Resolution(s)** | **`800×600`** (`Res=8`, recommended) · `640×480` · `1024×768` · `1280×1024` *(in-game Options → Graphics)* |
| **Frame Pacing** | `60 FPS` (`VSync` + `max_fps = 60`, delta-timed via `timeGetTime()`) |
| **Recommended Card Profile** | `Voodoo3` (`2.61`, unlocks `1024×768` / `1280×1024`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL, via `--ddraw=cnc-ddraw`) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Cyclone Studios and 3DO's 1999 biblical cyberpunk first-person shooter *Requiem: Avenging Angel* ships three dedicated Win32 executables: **3dfx Glide 2.x** (`3Dfx.exe` → `glide2x.dll`), **Direct3D** (`D3D.exe`), and built-in CPU software rendering (`Software.exe`). In Glide 2.x mode, the engine pairs dual-TMU `YIQ_422` NCC world textures (`TMU0`, ping-ponging `NCC0`/`NCC1`) with `16×16` `ARGB_1555` colored lightmaps (`TMU1`), real-time projected character shadows, and a W-buffer `GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS` HUD protection pass.

Under `glide-ng` with `Voodoo3` (`2.61`) and `win32_overlay = false`, *Requiem: Avenging Angel* runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL, paired with `--ddraw=cnc-ddraw`), and CPU Software — delivering smooth colored lightmaps, crisp character shadows, rock-solid HUD & status text, and clean level transitions.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`3Dfx.exe`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Full dual-TMU `YIQ_422` + `ARGB_1555` lightmaps, projected shadows, and up to `1280×1024` under `Voodoo3`. Requires `win32_overlay = false`. |
| **`D3D.exe`** | Direct3D 6 | No *(Comparison baseline)* | Launchable via `--variant=d3d`. |
| **`Software.exe`** | DirectDraw (CPU) | No *(Comparison baseline)* | Built-in CPU renderer (`--variant=sw_native`), lacks bilinear filtering and projected character shadows. |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\3DO\Requiem\` next to `3Dfx.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Host-Side InstallShield Extraction (`unshield`):** The retail `SETUP.EXE` spawns `_setup/Setup.exe` → `_INS5576._MP` asynchronously and fails with copy error `-115` under Wine. Extract `_setup/data1.cab` with `unshield`, copy `Critical_Files`, `3Dfx`, `D3D`, `Software_Rasterizer`, `Game_Levels`, `_setup/Maps`, and `Movies` into `C:\3DO\Requiem\`, and **rename `media/DIBs/Load_Screen` → `media/DIBs/Load Screen`** (`unshield` replaces spaces with underscores by default; `3Dfx.exe` hardcodes `media\dibs\load screen\loading.bmp` and crashes on level transition if the space is missing).
2. **Required Registry Keys:** Set `HKCU\Software\Wine\Version = win98`, `HKLM\Software\Microsoft\DirectX\Version = 4.06.02.0436` (clears the DirectX 6 startup check), `HKLM\Software\3DO\Requiem\InstallPath = C:\3DO\Requiem`, `CDDrive = D:\`, plus `HKCU\Software\Wine\X11 Driver\GrabFullscreen = Y` and `HKCU\Software\Wine\DirectInput\MouseWarpOverride = enable` for smooth 360° mouselook without Gamescope.
3. **Launch Without Gamescope:** *Requiem* closes Glide (`grSstWinClose`) and switches back to `640×480` DirectDraw on `Esc` pause menus and Smacker cutscenes. Running natively without Gamescope (`DEFAULT_GAMESCOPE="none"` + `win32_overlay = false`) preserves `Esc` menu visibility and level transitions on Vulkan.

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` extracts `data1.cab`, fixes `Load Screen`, copies `Maps`/`Movies`, and applies all registry keys automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo3, Linear, no Gamescope):
env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./3Dfx.exe"

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): ./run.sh --gl --ddraw=cnc-ddraw
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --preset=software)
# Resolution & Audio Setup Utility: ./run.sh config
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `3Dfx.exe` and launch directly.)*

---

## Visual Progression Gallery

All captures depict Act 1 (`800×600`) across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the game's built-in `Software.exe` baseline:

| Act 1 Street (`800×600`, Vulkan) | Act 1 Street (`800×600`, Vulkan HQ `4× MSAA`) | Act 1 Street (`800×600`, Built-in `Software.exe`) |
| :---: | :---: | :---: |
| ![Act 1 Street — Vulkan 800x600](./images/street_vk.jpg)<br>*Act 1 Street (`800×600`, Vulkan)* | ![Act 1 Street — Vulkan HQ 800x600](./images/street_hq.jpg)<br>*Act 1 Street (`800×600`, `4× MSAA`)* | ![Act 1 Street — Built-in Software.exe](./images/street_sw_native.jpg)<br>*Built-in `Software.exe` baseline (no bilinear / shadows)* |

| Act 1 Street (`800×600`, OpenGL WGL) | Act 1 Street (`800×600`, CPU Software) | Courtyard (`800×600`, Vulkan HQ `4× MSAA`) |
| :---: | :---: | :---: |
| ![Act 1 Street — OpenGL WGL 800x600](./images/street_gl.jpg)<br>*Act 1 Street (`800×600`, OpenGL WGL + `cnc-ddraw`)* | ![Act 1 Street — CPU Software 800x600](./images/street_sw.jpg)<br>*Act 1 Street (`800×600`, CPU Software)* | ![Courtyard — Vulkan HQ 800x600](./images/courtyard_hq.jpg)<br>*Courtyard & pigeons (`800×600`, `4× MSAA`)* |

---

## Visual Quality & Performance Tuning

- **Recommended Resolution & AA:** `800×600` or `1024×768` with [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) provides crisp geometry and clean lightmaps.
- **Direct HWND Attachment (`win32_overlay = false`):** Required in all presets — `3Dfx.exe` stalls right after `grBufferClear()` when a child overlay `HWND` is injected.

---

## Quirks, Known Issues & Controls

- **OpenGL 3.3 Core (WGL) Under Wine:** `3Dfx.exe` opens a `640×480` probe Glide context and immediately closes it to play DirectDraw Smacker intros (`3DOLogo.smk` / `CycloneLogo.smk`). Under Wine's builtin `ddraw`, detaching WGL from the shared `HWND` (`win32_overlay = false`) conflicts with Wine's subsequent DirectDraw GL context; pairing OpenGL WGL with `--ddraw=cnc-ddraw` resolves the conflict cleanly (with minor 2D menu/overlay glitches from `cnc-ddraw`). **Vulkan** (default) or **CPU Software** (`--preset=software`) are recommended for glitch-free play without a DirectDraw wrapper.
- **Pause Menu (`Esc`) Sizing Under Native Desktop:** Because `3Dfx.exe` renders `Esc` pause menus in `640×480` DirectDraw after `grSstWinClose()`, the pause menu appears at `640×480` in the top-left corner on high-DPI desktops without Gamescope while mouse hit-testing spans the window.
- **Mouselook Confinement:** Use `MouseWarpOverride = enable` (not `force`, which causes double-warp jitter) paired with `GrabFullscreen = Y` in Wine.
- **Avoid `Alt+Tab` on the 2D Main Menu (DirectDraw Quirk):** The main menu runs in pure DirectDraw before Glide initializes; `Alt+Tab` away and back loses the DirectDraw surfaces under Wine (`DDERR_SURFACELOST`), requiring mouse motion to repaint the menu and crashing `3Dfx.exe` if you then load a save.
- **QuickSave / QuickLoad:** `F5` saves (`Gamers/REQQUICK.sav`) and `F9` loads cleanly across restarts.
