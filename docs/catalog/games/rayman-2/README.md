# Rayman 2: The Great Escape (1999 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3 / `2.48` on Voodoo1) |
| **Glide Resolution(s)** | `640×480` · **`800×600`** *(default)* · `1024×768` · **`1280×1024`** · **`1600×1200`** *(unlocked on Voodoo3; auto-synced to `Ubi.ini` via `--variant=<res>` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | Internal `~63 FPS` (`16 ms`) frame cap (`max_fps = 60` optional) |
| **Recommended Card Profile** | `Voodoo3` (default, unlocks `1280×1024` / `1600×1200`) · `VoodooGraphics` (`2.48`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (`Voodoo1`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) · [`patches/kernel32-scan-fix.json`](./patches/kernel32-scan-fix.json) |
| **Status** | Verified |

---

## Overview

Ubisoft's 1999 3D platformer *Rayman 2: The Great Escape* uses a modular graphics plugin architecture configured via `GXSetup.exe` and `C:\windows\UbiSoft\Ubi.ini` (`Dll/GliVd1vf.dll` → `glide2x.dll` for 3dfx Glide 2.x, and `Dll/GliDX6vf.dll` for Direct3D 6).

Under `glide-ng`, all three backends (Vulkan, OpenGL 3.3 Core WGL, and CPU Software) lock cleanly at the game's internal `63.0 FPS` (`15.88 ms`) pacing with zero LFB reads and minimal PSO compilation (`4` PSO builds total on Vulkan).

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Rayman2.exe` + `Dll/GliVd1vf.dll`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Apply [`patches/kernel32-scan-fix.json`](./patches/kernel32-scan-fix.json) to fix the startup `FindKernel32Base` SEH hang on Wine (`win64` WoW64 & `win32`). Select `Glide2` (`GliVd1`) in `GXSetup.exe` / `Ubi.ini`. |
| **`Rayman2.exe` + `Dll/GliDX6vf.dll`** | Direct3D 6 | No *(Comparison baseline)* | Selectable via `GXSetup.exe`. |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `Rayman2.exe`.

### Prefix & Media Setup (Wine)

1. **Unpack the retail CD natively (skip decoy `*.DAT` files):** Stock `D:\SetupUbi.exe` exits without installing under WoW64 Wine, and `Data/World/Levels/` on the retail CD contains 24 oversized anti-piracy decoy files (`ANIMS*.DAT`, `GRAPHICS*.DAT`, `MUSIC*.DAT` — `6.92 GB` of fake entries pointing past the end of the `647 MB` ISO). Copy `Rayman2.exe`, `GXSetup.exe`, `Dll/`, and `Data/` while excluding `Data/World/Levels/*.DAT`, copy `Dll/SND_CPA_MMX.ini` → `Dll/SND_CPA.ini`, and write `C:\windows\UbiSoft\Ubi.ini`.
2. **Apply the declarative `FindKernel32Base` fix:** `Rayman2.exe` contains a broken SEH memory-scanning loop (`0x00447C0C` / `0x00447C8A`) that hangs indefinitely at startup on Wine (`win64` WoW64 and `win32`). Apply [`patches/kernel32-scan-fix.json`](./patches/kernel32-scan-fix.json) and set `Version=winxp` (avoids 16-bit `krnl386.exe16` thunks on `win64` WoW64):

```bash
WINEPREFIX=/path/to/prefix wineboot -u
WINEPREFIX=/path/to/prefix wine reg add \
  'HKCU\Software\Wine' /v Version /t REG_SZ /d winxp /f

python3 scripts/apply_catalog_patch.py \
  rayman-2/kernel32-scan-fix /path/to/prefix/drive_c/UbiSoft/Rayman2/Rayman2.exe
```

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` handles CD extraction, `SND_CPA.ini`, `Ubi.ini`, `Version=winxp`, and `BINARY_PATCHES` automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo3, Linear) at 800x600 via gamescope:
gamescope -W 800 -H 600 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./Rayman2.exe

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo1 (Glide 2.48): swap glide-ng.ini -> glide-ng.voodoo1.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `Rayman2.exe`, run `GXSetup.exe` to select `Glide2`, and launch `Rayman2.exe`.)*

---

## Visual Progression Gallery

All captures depict the `800×600` waterfall menu, the `1280×1024 4× MSAA` Vulkan HQ showcase, and the opening prison-ship scene across `glide-ng`'s Vulkan, OpenGL 3.3 Core (WGL), and CPU Software backends alongside the native Direct3D 6 (`GliDX6vf.dll`) baseline:

| Main Menu (`800×600`, Vulkan) | Prison Ship (`1280×1024 4× MSAA`, Vulkan HQ) |
| :---: | :---: |
| ![Menu — Vulkan 800x600](./images/menu_vk.jpg)<br>*Waterfall Menu (`800×600`, Vulkan)* | ![Prison Ship — Vulkan 1280x1024 4x MSAA](./images/scene_hq_1280.jpg)<br>*Prison Ship (`1280×1024 4× MSAA`, Vulkan HQ)* |

| `glide-ng` Vulkan (`800×600`) | `glide-ng` OpenGL 3.3 Core (WGL) | `glide-ng` CPU Software (AVX2/AVX-512) | Native Direct3D 6 (`GliDX6vf.dll`) |
| :---: | :---: | :---: | :---: |
| ![Opening — Vulkan](./images/scene_vk.jpg)<br>*Prison Ship (`800×600`, Vulkan)* | ![Opening — OpenGL WGL](./images/scene_gl.jpg)<br>*Prison Ship (`800×600`, OpenGL WGL)* | ![Opening — CPU Software](./images/scene_sw.jpg)<br>*Prison Ship (`800×600`, CPU Software — Silver Lum glow)* | ![Opening — Native Direct3D 6](./images/scene_dx6.jpg)<br>*Prison Ship (`800×600`, Native D3D6 baseline)* |

---

## Visual Quality & Performance Tuning

- **Locked `63.0 FPS` Reference Performance (`800×600`, `0` LFB reads):**
  - **Vulkan:** `63.0` median FPS (`15.88 ms` frame time, `0.19 ms` present, `4` total PSO builds)
  - **OpenGL 3.3 Core (WGL):** `63.0` median FPS (`15.88 ms` frame time, `0.21 ms` present)
  - **CPU Software:** `63.0` median FPS (`15.88 ms` frame time, `0.37 ms` present)
- **Anti-Aliasing:** [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) cleans up foliage and character silhouettes with plenty of GPU headroom.

---

## Quirks, Known Issues & Controls

- **Startup hang (`FindKernel32Base` SEH loop):** Always apply [`patches/kernel32-scan-fix.json`](./patches/kernel32-scan-fix.json) (`BINARY_PATCHES` in [`game.sh`](./game.sh)) and keep `HKCU\Software\Wine\Version = winxp` on `win64` WoW64 prefixes.
- **Loading-bar freeze at 100% under `ntsync`:** Pin to a single CPU core (`CPU_AFFINITY="0"` in [`game.sh`](./game.sh) / `taskset -c 0`) to prevent a multi-core loading-thread race exposed by low-latency `ntsync` synchronization.
- **6.92 GB decoy `*.DAT` files on retail CD:** Copying `Data/` verbatim fails with I/O errors on `GRAPHICS2.DAT` / `MUSIC2.DAT`; exclude `Data/World/Levels/*.DAT`.
- **Missing `Dll/SND_CPA.ini`:** When unpacking manually without `SetupUbi.exe`, copy `Dll/SND_CPA_MMX.ini` to `Dll/SND_CPA.ini`.
- **Mid-game `"CD MISSING!"` Robo-Pirate screen:** *Rayman 2* performs periodic CD/SafeDisc checks during gameplay. Apply Ubisoft's official Level 10 CD fix (`Ray2Patcher.exe` — run automatically by `post_patch()` in [`game.sh`](./game.sh) when `Rayman_2_the_Great_Escape_Level_10_CD_fix.rar` is present in `PATCH_DIR`), and keep the disc mounted on `D:`.
- **In-game `VIDEO → RESOLUTION → HIGH` (`1024×768`) switch hang:** Changing resolution inside the in-game Video menu triggers a full `grGlideShutdown()` → `grGlideInit()` teardown that can hang under Wine/Gamescope. Select `1024×768` ahead of time in `GXSetup.exe` (`./run.sh setup`) or `Ubi.ini` (`GLI_Mode=1 - 1024 x 768 x 16`) and launch with `--variant=1024`.
