# Total Annihilation: Kingdoms (1999 — Win32 3dfx Glide 3.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 *(v3.0BB official patch, 2000)* |
| **Platform(s)** | `Win32 / Wine (glide3x.dll)` |
| **Glide API & Version** | **Glide 3.x** (`3.10` on Voodoo3 / `3.03` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` (menus) · `640×480` / `800×600` / `856×480` / `960×720` / `1024×768` (Voodoo2) · `1280×1024` / `1600×1200` exposed on Voodoo3 |
| **Frame Pacing** | Uncapped in-game (`~30 FPS` in frontend menu; `max_fps = 60` optional) |
| **Recommended Card Profile** | `Voodoo3` (default) · `Voodoo2` (`3.03`, up to `1024×768`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) (`Voodoo2`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Cavedog Entertainment's 1999 fantasy real-time strategy title *Total Annihilation: Kingdoms* ships with a native **Glide 3.x** renderer (`Glide3x.dll`) alongside Direct3D and Software modes, selectable through `ChooseRenderer.exe` (or by passing `-forcerendererchoice` to `Kingdoms.exe`).

In Glide 3.x mode, the frontend menu opens at `640×480` and gameplay switches cleanly into higher resolutions (`800×600`, `1024×768`, and Voodoo3 modes) with zero LFB lock overhead (`0R/0W`). Under `glide-ng`, all three backends (Vulkan, OpenGL 3.3 Core WGL, and CPU Software) render cleanly at high frame rates (`500–630+ FPS` uncapped at `640×480` on reference hardware).

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Kingdoms.exe` (`v3.0BB`, Glide 3.x)** | **Glide 3.x (`glide3x.dll`)** | **Yes (Recommended)** | Official v3.0BB patch (`tak30bbupdate.exe`). Select **`Glide 3.x (Full-Screen) 3dfx Voodoo (glide-ng)`** in `ChooseRenderer.exe` and launch with **`-fixcursor`** when desktop/gamescope resolution exceeds `640×480`. |
| **`Kingdoms.exe` (Direct3D 6)** | Direct3D 6 | No *(Not recommended on Wine)* | Selectable via `ChooseRenderer.exe` (`Direct3D (Full-Screen)` / `Direct3D (Windowed)`). Very slow under WineD3D compared to Glide 3.x. |
| **`Kingdoms.exe` (Native Software)** | CPU Software | No *(Comparison baseline)* | Selectable via `ChooseRenderer.exe` (`Software (Full-Screen)`). |

---

## Setup & Launch

Copy `win32/glide3x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `Kingdoms.exe` and `ChooseRenderer.exe`.

### Prefix & Media Setup (Wine)

1. **Unpack the retail CD natively:** Stock InstallShield 5 `D:\Setup.exe` spawns `_INS5576._MP` asynchronously under Wine and exits early (causing `MoveData` error `-106`). Unpack `data1.cab` via `unshield` into `C:\Cavedog\Kingdoms\`, then copy `*.hpi`, `KINGDOMS.ID`, and `Movies/` from the CD.
2. **Apply the official v3.0BB patch natively:** `tak30bbupdate.exe` is a 16-bit Wise SFX (`GLBSInstall`), which fails under WoW64 `winevdm.exe`. Extract `%MAINDIR%` natively with `rewise` and merge it into `C:\Cavedog\Kingdoms\`.
3. **Register paths & select Glide 3.x:** Keep the retail CD image mounted (CDEmu `TAK.ccd` for v3.0 SafeDisc 1), set the registry keys below, and run `ChooseRenderer.exe` with `glide3x.dll` present:

```bash
WINEPREFIX=/path/to/prefix wineboot -u
WINEPREFIX=/path/to/prefix wine reg add \
  'HKCU\Software\Wine' /v Version /t REG_SZ /d win98 /f
WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Cavedog Entertainment\Kingdoms' /v Path /t REG_SZ /d 'C:\Cavedog\Kingdoms' /f
WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Cavedog Entertainment\Kingdoms' /v CDPath /t REG_SZ /d 'D:' /f

# Select "Glide 3.x (Full-Screen) 3dfx Voodoo (glide-ng)"
WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide3x=n" \
  wine "C:\\Cavedog\\Kingdoms\\ChooseRenderer.exe"
```

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` handles `unshield`, `*.hpi`/`Movies/`, and `rewise` v3.0 patching automatically, followed by `./run.sh setup`.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

*Total Annihilation: Kingdoms* opens its menu at `640×480` and gameplay at up to `1024×768`+ without changing the Win32 desktop mode. Pass Cavedog's built-in **`-fixcursor`** flag (added in v2.0/v3.0) and keep `presentation_filter = linear` so both the `640×480` menu and `1024×768` gameplay scale smoothly with 1:1 mouse alignment inside `gamescope`:

```bash
# Default Vulkan (Voodoo3, Linear) at 1024x768 via gamescope:
gamescope -W 1024 -H 768 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide3x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./Kingdoms.exe -fixcursor

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo2 (up to 1024x768): swap glide-ng.ini -> glide-ng.voodoo2.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide3x.dll` and `glide-ng.ini` next to `Kingdoms.exe`, run `ChooseRenderer.exe` to select `Glide 3.x (Full-Screen)`, and launch `Kingdoms.exe -fixcursor`.)*

---

## Visual Progression Gallery

All captures depict the `640×480` main menu, campaign opening (`640×480` across Vulkan, OpenGL 3.3 Core WGL, and CPU Software, plus `1280×1024` Voodoo3 Vulkan), and native Direct3D 6 / Software baselines:

| Main Menu (`640×480`, Vulkan) | `glide-ng` Vulkan (`1280×1024` Voodoo3) |
| :---: | :---: |
| ![Main Menu — Vulkan](./images/menu_vk.jpg)<br>*Main Menu (`640×480`, Vulkan)* | ![Gameplay — Vulkan 1280x1024](./images/gameplay_vk_1280.jpg)<br>*Campaign (`1280×1024`, Voodoo3 Vulkan)* |

| `glide-ng` Vulkan (`640×480`) | `glide-ng` OpenGL 3.3 Core (WGL) | `glide-ng` CPU Software (AVX2/AVX-512) |
| :---: | :---: | :---: |
| ![Gameplay — Vulkan](./images/gameplay_vk.jpg)<br>*Campaign (`640×480`, Vulkan — smooth fog-of-war)* | ![Gameplay — OpenGL WGL](./images/gameplay_gl.jpg)<br>*Campaign (`640×480`, OpenGL WGL)* | ![Gameplay — CPU Software](./images/gameplay_sw.jpg)<br>*Campaign (`640×480`, CPU Software — `magFilter` bilinear)* |

| Native Direct3D 6 (WineD3D) | Native CPU Software |
| :---: | :---: |
| ![Gameplay — Native D3D6](./images/gameplay_native_d3d.jpg)<br>*Native Direct3D 6 (slow under WineD3D)* | ![Gameplay — Native Software](./images/gameplay_native_sw.jpg)<br>*Native Software Renderer baseline* |

---

## Visual Quality & Performance Tuning

- **Uncapped Reference Performance (`640×480`, `v3.0BB`, `0R/0W` LFB):**
  - **Vulkan:** `600.6` median FPS (`1.67 ms` frame time, `2` total PSO builds)
  - **OpenGL 3.3 Core (WGL):** `499.8` median FPS (`2.00 ms` frame time)
  - **CPU Software:** `636.1` median FPS (`1.57 ms` frame time)
- **Scaling & Anti-Aliasing:** All presets enable `presentation_filter = linear` to smooth `640×480` menu typography inside a `1024×768` `gamescope` window, and `no_dither_sub = true` to preserve 24-bit lighting gradients. Use [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`) for crisp 3D unit silhouettes on Vulkan.
- **High-Resolution Unlocks:** `card_model = Voodoo3` (default) exposes `1152×864`, `1280×960`, `1280×1024`, and `1600×1200` through `grQueryResolutions` alongside Voodoo2's `640×480`–`1024×768` modes.

---

## Quirks, Known Issues & Controls

- **`ChooseRenderer.exe` does not list Glide 3.x:** `ChooseRenderer.exe` queries `Glide3x.dll`'s Win32 `VS_VERSION_INFO` resource for the legacy ANSI block `\StringFileInfo\040904E4\FileVersion` and `\StringFileInfo\040904E4\Graphics Subsystem` before calling `grGet(GR_NUM_BOARDS)`. Requires `glide-ng` with `040904E4` + `Graphics Subsystem` metadata (post-`0.9.4`).
- **Menu clicks land at offset positions at `1024×768`:** Because the menu runs at `640×480` inside a `1024×768` `gamescope` desktop, always pass **`-fixcursor`** on the command line (or type `+fixcursor` in the in-game chat console).
- **Cursor hidden in the `640×480` menu at `1280×1024` / `1600×1200`:** TAK hides its Glide cursor whenever the Win32 mouse coordinate lies outside `0..639 × 0..479`. At `1024×768` (the `game.sh` default), screen center `(512, 384)` starts inside the menu, whereas at `1280×1024` `(640, 512)` or after quitting a high-res map, the pointer starts outside — simply sweep the mouse **up-left** into the top-left `640×480` quadrant and the cursor reappears immediately. *(Retail `v3.0BB`'s `KINGDOMS.icd` is SafeDisc 1 encrypted, so binary-patching this check is not practical on the retail executable.)*
- **Rough / aliased `640×480` menu text inside `1024×768`:** Keep `presentation_filter = linear` (enabled in all presets) to avoid uneven `1.6×` non-integer nearest-neighbor scaling on menu fonts.
- **Skip intro movie:** Append `-skiplogo` to `Kingdoms.exe` (`RUN_CMD=("Kingdoms.exe" "-fixcursor" "-skiplogo")`).
