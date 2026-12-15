# Metal Fatigue (2000 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2000 |
| **Platform(s)** | `Win32 / Wine (GlideRendEng.dll → glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3) |
| **Glide Resolution(s)** | `640×480` · `800×600` · `960×720` · `1024×768` · **`1280×1024`** · `1600×1200` *(Voodoo3 profile; selectable in Options or via `--variant=640|800|960|1024|1280|1600` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | `60 FPS` (`max_fps = 60`, Gamescope `1280x1024` default for mouse confinement) |
| **Recommended Card Profile** | `Voodoo3` (unlocks `1280×1024` and `1600×1200`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) · [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) · [`patches/opengl-ext-fix.json`](./patches/opengl-ext-fix.json) |
| **Status** | Verified |

---

## Overview

Zono and Psygnosis' 2000 multi-level 3D real-time strategy game *Metal Fatigue* (featuring modular Combots fighting simultaneously across orbit, surface, and underground layers) uses **3dfx Glide 2.x** (`GlideRendEng.dll` → `glide2x.dll`) as its primary hardware renderer — in fact, the DRM-free GOG release bundles a Glide wrapper by default and relegates `DirectXRendEng.dll` and `OpenGLRendEng.dll` to `_unsupported/`. Unlike the native Direct3D renderer (which exhibits dark tile-grid seam lines across terrain), Glide renders seamless blended terrain, dynamic shadows, lighting, and smooth 60 FPS gameplay.

Under `glide-ng` with the `Voodoo3` profile, *Metal Fatigue* v1.04 runs with **zero warnings and zero critical errors** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software — sustaining locked `60 FPS` across every backend (including CPU Software) with zero LFB reads/writes and full Indeo 5 `.avi` cinematic playback.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`MFatigue.exe` (GOG v1.04 Hotfix) + `GlideRendEng.dll`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | DRM-free GOG installer unpacked unattended via `innoextract`; GOG's bundled nGlide DLLs are stripped so `glide-ng` loads via `WINEPATH`. Requires [`ram-check-fix.json`](./patches/ram-check-fix.json) (`0xb512: 7d → 73`, `jge` → `jae`) on hosts with `>2 GB` RAM. |
| `MFatigue.exe` + `OpenGLRendEng.dll` | OpenGL 1.1 | N/A | Available via `./run.sh --variant=opengl` once [`opengl-ext-fix.json`](./patches/opengl-ext-fix.json) fixes the `GL_EXTENSIONS` startup log buffer overflow (`0x1389: 20 75 → 90 51`). |
| `MFatigue.exe` + `DirectXRendEng.dll` | Direct3D 7 | N/A | Available via `./run.sh --variant=d3d` for side-by-side comparison (exhibits visible terrain tile-grid seams). |
| Retail 2-CD Edition (`cd1.nrg` / `cd2.nrg`) | Glide 2.x | Partial | Menus and hardware detection work with the same `>2 GB` RAM fix, but starting a campaign/skirmish invokes `SJE_CdPlayerClass` CD-Audio TOC copy protection (`D:\texture.dat`) that fails on `.nrg` images under Wine + CDEmu. Use the DRM-free GOG v1.04 release. |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/metal-fatigue && cd ~/Games/metal-fatigue
glide-wine init --catalog=metal-fatigue

./run.sh install   # Unpacks GOG v1.04 (innoextract), strips nGlide, installs Indeo 5 (ir50_32.dll), runs HardwareDetect.exe, applies declarative patches
./run.sh           # Vulkan 1x, Voodoo3, 1280x1024 in Gamescope (default)
```

Optional overrides:

```bash
./run.sh --preset=hq        # Vulkan 4x MSAA + Linear (recommended for crisp menus & Combot edges)
./run.sh --gl               # OpenGL 3.3 Core (WGL)
./run.sh --sw               # CPU Software Reference (60 FPS capable)
./run.sh --variant=1600     # 1600x1200 Glide 2.x (Voodoo3)
./run.sh --variant=1024     # 1024x768 Glide 2.x
./run.sh --variant=800      # 800x600 Glide 2.x
./run.sh --variant=640      # 640x480 Glide 2.x
./run.sh --variant=opengl   # Native OpenGL baseline (patched via opengl-ext-fix.json)
./run.sh --variant=d3d      # Native Direct3D baseline
```

### Manual Windows / Wine Setup

1. Unpack the DRM-free GOG *Metal Fatigue* v1.04 installer (`innoextract`) into `C:\Games\MetalFatigue\`, flatten `app/`, and delete GOG's bundled `glide*.dll`, `3DfxSpl*.dll`, and `nglide_*` files.
2. Apply the declarative >2 GB RAM fix [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) (`0xb512: 7d → 73`) to `MFatigue.exe` so `GlobalMemoryStatus()` does not abort with `"Not enough memory to run Metal Fatigue!"`.
3. Copy `win32/glide2x.dll` from the `glide-ng` release archive and [`glide-ng.ini`](./glide-ng.ini) into `C:\Games\MetalFatigue\`.
4. Under Wine, set `WINEDLLOVERRIDES="glide2x=n"`, run `HardwareDetect.exe` once to register `driver:1` (`GLIDE  : Glide compatible 3D card\n,2,-1`), and install Intel Indeo 5 (`ir50_32.dll`) into `syswow64/` for `.avi` cinematic playback.

---

## Visual Progression Gallery

| Vulkan `1×` (`glide-ng.ini`, Voodoo3) | Vulkan HQ (`4× MSAA`, Linear) |
| :---: | :---: |
| ![Metal Fatigue Vulkan 1x](./screenshots/mission_vk.jpg) | ![Metal Fatigue Vulkan HQ](./screenshots/mission_hq.jpg) |
| **OpenGL 3.3 Core (WGL)** | **CPU Software Reference (`glide-ng --sw`)** |
| ![Metal Fatigue OpenGL 3.3 Core](./screenshots/mission_gl.jpg) | ![Metal Fatigue glide-ng Software](./screenshots/mission_sw.jpg) |
| **Native OpenGL Baseline (`--variant=opengl`)** | **Native Direct3D Baseline (`--variant=d3d`, note terrain seams)** |
| ![Metal Fatigue Native OpenGL](./screenshots/mission_opengl_native.jpg) | ![Metal Fatigue Native Direct3D](./screenshots/mission_d3d_native.jpg) |

---

## Visual Quality & Performance Tuning

- **Default (`glide-ng.ini`, Voodoo3 `1280×1024`):** Clean `60 FPS` pacing with zero LFB reads/writes and Gamescope mouse confinement (`DEFAULT_GAMESCOPE="1280x1024"`).
- **High Quality (`glide-ng.hq.ini` — Recommended on HiDPI / non-integer displays):** Enables `4× MSAA`, `presentation_filter = linear`, and `no_dither_sub = true`. Because *Metal Fatigue*'s menus use thin 1 px bitmap text scaled up inside the framebuffer, `linear` presentation filtering eliminates the stair-stepping/shimmer seen with `nearest` on non-integer host monitors.
- **CPU Software (`glide-ng.software.ini`):** Pure geometry + texture streaming (`0` LFB R/W) allows CPU Software to sustain locked `60 FPS` at `640×480`–`800×600` with identical visual fidelity.

---

## Quirks, Known Issues & Controls

- **>2 GB RAM Signed Overflow (`ram-check-fix.json`):** `MFatigue.exe` compares `GlobalMemoryStatus()` against `32,000,000` bytes (`0x01e84800`) using a signed `jge` (`7d`), causing any modern host reporting `>= 2 GB` RAM to spin after spawning `cmd.exe /c errorbox Not enough memory to run Metal Fatigue!`. [`game.sh`](./game.sh) applies [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) (`7d` → `73` unsigned `jae`) automatically.
- **Indeo 5 Cinematics on WoW64 (`ir50_32.dll`):** All 6 `.avi` movies use Intel Indeo 5 (`IV50`, `256×256`) decoded via `MSVFW32!ICLocate`. Because `winetricks icodecs` invokes a 16-bit installer that fails on modern WoW64 Wine, `post_install()` in [`game.sh`](./game.sh) fetches/verifies `iv5setup.exe` (SHA-256 checked) and extracts `ir50_32.dll` directly into `syswow64/` via `cabextract` + `unshield`.
- **OpenGL Baseline Overflow (`opengl-ext-fix.json`):** GOG's `_unsupported/OpenGLRendEng.dll` overflows an internal buffer when logging modern `GL_EXTENSIONS` strings (`EAX=0x5f425241` `"ARB_"`). [`patches/opengl-ext-fix.json`](./patches/opengl-ext-fix.json) fixes this in 2 bytes while preserving GOG's `_INMM.dll` music import.
- **`HardwareDetect.exe` Registry Format:** `MFatigue.exe` requires a literal newline before `,2,-1` in `HKLM\SOFTWARE\Psygnosis\Metal Fatigue\driver:1`. `post_install()` runs `HardwareDetect.exe` silently with `glide2x.dll` on `WINEPATH` so all 3 drivers register cleanly.
- **Controls:** `LMB` select / issue orders, `RMB` context action / move / attack, screen edges or arrow keys pan (confined inside Gamescope), `PageUp` / `PageDown` switch Orbit / Surface / Underground layers, `Esc` menu.
