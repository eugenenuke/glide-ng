# Descent 3 (1999 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3) |
| **Glide Resolution(s)** | **`640×480`** (`Res=7`, menus & low-res) · **`800×600`** (`Res=8`) · **`1024×768`** (`Res=12`, recommended in-game) |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | **`Voodoo3` (`2.61`, default)** |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Outrage Entertainment and Interplay's 1999 six-degrees-of-freedom shooter *Descent 3* ships a unified Win32 binary (`MAIN.EXE`, launched directly with `-launched` or via `Descent 3.exe`) supporting **3dfx Glide 2.x** (`glide2x.dll`), OpenGL, and Direct3D. While OpenGL and Direct3D expose `1280×960` and `1600×1200`, Glide 2.x (`GrScreenResolution_t`) has no `1280×960` mode and tops out at **`1024×768`** (`Res=12`), running its 2D/LFB menus at `640×480` and transitioning cleanly into `1024×768` for the Fusion Engine's dynamic lightmaps, volumetric coronas, 3D cockpit displays, and seamless indoor/outdoor portals.

Under `glide-ng` with `Voodoo3` (`2.61`), *Descent 3* v1.4 runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, handling all four `640×480` ↔ `1024×768` `grSstWinOpen` → `grGlideShutdown` transitions cleanly with pixel-accurate parity across every backend.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`MAIN.EXE` v1.4** *(`-launched -glide`)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Highest standard Glide 2.x resolution ≤ 1280 is **`1024×768`** (`Res=12`). Reads `HKLM\SOFTWARE\Outrage\Descent3\PreferredRenderer = 4` (`Glide`). |
| **`Descent 3.exe`** | Win32 Launcher | Utility | Configuration launcher (`./run.sh config`). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Games\Descent3\` next to `MAIN.EXE` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Bypassing InstallShield 5 Async Fork (`Setup.exe`):** Retail CD1's `Setup.exe` forks `_INS5576._MP` asynchronously and hits `-113`/`-117` file-copy errors under Wine. Extract `data1.cab` (`Core_Files/`) natively via `unshield`, copy CD1 `missions/` and `movies/` into `C:\Games\Descent3\`, and apply the official US v1.4 patch (`d3_us_1.4_patch.exe`).
2. **Direct Launch Registry Keys:** `MAIN.EXE` reads **`HKLM\SOFTWARE\Outrage\Descent3`** (32-bit `Wow6432Node` on `win64`). Set `PreferredRenderer = 4` (`REG_DWORD`, Glide) and `RS_resolution = 4` (`1024×768`), then pass `-launched -glide -Width 1024 -Height 768`.

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` extracts `data1.cab` via `unshield`, copies CD1 `missions/` & `movies/`, sets the registry keys, and stages/runs the US v1.4 patch automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo3, Linear) at 1024x768 via gamescope:
gamescope -W 1024 -H 768 -F linear --force-grab-cursor -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./MAIN.EXE" -launched -glide -Width 1024 -Height 768

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --preset=software)
# Alternate Glide resolutions: ./run.sh --variant=800 or ./run.sh --variant=640
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `MAIN.EXE` and launch directly.)*

---

## Visual Progression Gallery

All captures depict the `640×480` Main Menu (`v1.4`), the `1024×768` Deimos PTMC Data Retention Center intro, and the `1024×768` Pyro-GL cockpit across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software:

| Main Menu (`640×480`, Vulkan HQ) | Deimos Intro (`1024×768`, Vulkan HQ) | Pyro-GL Cockpit (`1024×768`, Vulkan) |
| :---: | :---: | :---: |
| ![Main Menu — Vulkan HQ 640x480](./images/menu_hq.jpg)<br>*Main Menu (`640×480`, `v1.4`)* | ![Deimos Intro — Vulkan HQ 1024x768](./images/intro_hq.jpg)<br>*Deimos PTMC Intro (`1024×768`, `4× MSAA`)* | ![Cockpit — Vulkan 1024x768](./images/cockpit_vk.jpg)<br>*Pyro-GL Cockpit (`1024×768`, Vulkan)* |

| Pyro-GL Cockpit (`1024×768`, Vulkan HQ `4× MSAA`) | Pyro-GL Cockpit (`1024×768`, OpenGL WGL) | Pyro-GL Cockpit (`1024×768`, CPU Software) |
| :---: | :---: | :---: |
| ![Cockpit — Vulkan HQ 1024x768](./images/cockpit_hq.jpg)<br>*Pyro-GL Cockpit (`1024×768`, `4× MSAA`)* | ![Cockpit — OpenGL WGL 1024x768](./images/cockpit_gl.jpg)<br>*Pyro-GL Cockpit (`1024×768`, OpenGL WGL)* | ![Cockpit — CPU Software 1024x768](./images/cockpit_sw.jpg)<br>*Pyro-GL Cockpit (`1024×768`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Recommended Backend:** **Vulkan** (`glide-ng.ini` or `glide-ng.hq.ini` with `4× MSAA`) delivers the lowest draw-call overhead across *Descent 3*'s ~360 small lightmapped batches per frame; OpenGL WGL has noticeably higher per-draw CPU overhead on the same workload, while CPU Software also runs smoothly at `1024×768`.

---

## Quirks, Known Issues & Controls

- **Registry Location & Renderer IDs:** `MAIN.EXE` reads `HKLM\SOFTWARE\Outrage\Descent3\PreferredRenderer` (32-bit `Wow6432Node`) where `4` = Glide, `2` = OpenGL, and `3` = Direct3D; any value `> 4` triggers *"Error: No renderer set"*.
- **Native OpenGL / Direct3D Under Wine:** Stock *Descent 3* OpenGL and Direct3D paths exhibit rendering corruption and severe slowdown under Wine; **Glide 2.x via `glide-ng`** is the cleanest way to run the retail binary.
