# Wine / Proton Glide Launcher (`glide-wine`)

`glide-wine` (`tools/glide-wine/glide-wine`) is a declarative per-game Wine and Proton launcher for Win32 3dfx Glide 2.11, 2.x, and 3.x titles on Linux. It manages isolated Wine prefixes, switches Glide and DirectDraw wrappers without mutating game directories, automates disc mounting and binary patching, and exposes repeatable debugging, profiling, and screenshot capture workflows.

---

## 1. Overview

Key capabilities:
- **Non-destructive wrapper switching:** Injects `glide-ng` (`gng`), `nGlide`, `dgVoodoo2`, `dgVoodoo2 Napalm`, or `native` via `WINEPATH` and `WINEDLLOVERRIDES` instead of copying DLLs into the game directory.
- **Orthogonal DirectDraw & Direct3D layering:** Pairs an independent DirectDraw wrapper (`cnc-ddraw`, `dgvoodoo`, `dxwrapper`, `ddrawcompat`, or Wine `builtin`) via `--ddraw=<name>` for 2D menus/FMVs, or a Vulkan Direct3D translator (`dxvk[@ver]`, `d7vk[@ver]`, or Wine `builtin` WineD3D) via `--d3d=<name>` for Direct3D baselines and hybrid titles.
- **Multi-runner support:** Discovers system Wine, Lutris Wine/GE-Proton runners (`wine-ge-8-26`, etc.), and Steam Proton (invoked via `umu-run` or directly via `--no-umu`).
- **Declarative per-game lifecycle:** Drives prefix creation, `REG_KEYS` (auto-mirrored to `Wow6432Node` on `win64`), `WINETRICKS_VERBS`, `install`, `patch`, `BINARY_PATCHES` (`scripts/apply_catalog_patch.py`), `setup`, `shell`, and `doctor` from a single `game.sh`.
- **Media & display integration:** Handles CDEmu mixed-mode and pure Redbook Audio CDs (`CDIMG`, `INSTALL_CDIMG` / `CDIMG_INSTALL`), `gamescope` microcompositor framing, Wine virtual desktops, CPU affinity (`CPU_AFFINITY`), and automatic bridging of the Linux global user INI (`~/.config/glide-ng/glide-ng.ini`).

---

## 2. Setup & Configuration

### Optional Symlink & Tab Completion

```bash
# Optional: put glide-wine on PATH
ln -sfn /path/to/glide-ng/tools/glide-wine/glide-wine ~/.local/bin/glide-wine

# Install Bash completion for glide-wine and the conflict-free ./run.sh dispatcher
glide-wine --install-completion
```

The `./run.sh` completion dispatcher detects whether a directory's `./run.sh` points to `glide-dosbox` or `glide-wine` and delegates completions cleanly without conflicts.

### Host Configuration (`wine-launcher.conf`)

Machine-local paths (wrapper DLL directories, runners, disc library) are read from `${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/wine-launcher.conf` (override with `GLIDE_WINE_CONF`):

```bash
# Example ~/.config/glide-ng/wine-launcher.conf
MEDIA_DIR="/path/to/disc-images"
GNG_WIN32_DIR="/path/to/glide-ng/build_release/win32/bin"
NGLIDE_DIR="/path/to/wrappers/nglide"
DGVOODOO_DIR="/path/to/wrappers/dgvoodoo"
DGVOODOO_NAPALM_DIR="/path/to/wrappers/dgvoodoo/Napalm"
DDRAW_DIR="/path/to/ddraw-wrappers"
D3D_DIR="/path/to/d3d-wrappers"                       # auto-derived from sibling of DDRAW_DIR if unset
D3D_DXVK_VERSIONS_DIR="/path/to/d3d-wrappers/dxvk"    # or D3D_DXVK_DIR for a single version
D3D_DXVK_DEFAULT_VERSION="2.6.1"                      # optional default for bare --d3d=dxvk
D3D_D7VK_VERSIONS_DIR="/path/to/d3d-wrappers/d7vk"    # or D3D_D7VK_DIR for a single version
D3D_D7VK_DEFAULT_VERSION="1.1"                        # optional default for bare --d3d=d7vk
WINE_RUNNERS_DIR="$HOME/.local/share/lutris/runners/wine"
```

Every path variable can also be overridden per invocation via environment variables. Run `glide-wine doctor` inside any game folder to inspect auto-discovered binaries, 32-bit Vulkan ICDs, CDEmu state, and wrapper paths.

---

## 3. Quick Start & Game Lifecycle

### Scaffolding from the Compatibility Catalog

Catalog titles that ship a `game.sh` (and drop-in `glide-ng*.ini` presets) can be initialized in one command:

```bash
glide-wine init --game-dir=/path/to/messiah --catalog=messiah
cd /path/to/messiah
./run.sh doctor     # verify Wine, 32-bit Vulkan ICD, CDEmu, wrapper DLLs, and disc paths
./run.sh install    # initialize prefix, apply REG_KEYS, run install + post_install + auto-patch
./run.sh --preset=hq
```

To scaffold a custom (non-catalog) title:

```bash
glide-wine init --game-dir=/path/to/my-game --cdimg=/path/to/disc.cue --win-dir="MyGame"
```

### Core Actions

| Action | Behavior |
| :--- | :--- |
| `run` *(default)* | Mounts `CDIMG` (if configured), runs `pre_run()`, launches `RUN_CMD` with active wrapper/preset/Gamescope/affinity. |
| `install` | Creates the Wine prefix if missing, installs `WINETRICKS_VERBS`, applies `REG_KEYS`/`REG_FILES`, mounts `INSTALL_CDIMG` (alias `CDIMG_INSTALL`, fallback `CDIMG`), runs `INST_CMD` and `post_install()`, then chains `patch` unless `--no-patch` is passed. |
| `patch` | Runs `pre_patch()`, `PATCH_CMD`, `post_patch()`, and applies any declared `BINARY_PATCHES` via `scripts/apply_catalog_patch.py`. |
| `setup` (`conf`, `reconfigure`) | Runs `CONF_CMD` inside the prefix (e.g., `olcfg.exe`, `3DSetup.exe`). |
| `reg` | Applies `REG_KEYS` and `REG_FILES` (`--dry-run` previews generated `.reg` content). |
| `shell` (`sh`, `cmd`) | Opens an interactive Wine `cmd` console with the CD mounted (pass `--cd` to start in the CD root). |
| `exec` | Runs an arbitrary Win32 command inside the prefix (`./run.sh exec -- TOOL.EXE`). |
| `winecfg` / `regedit` / `joy` | Launches `winecfg`, `regedit`, or `joy.cpl` inside the game's prefix. |
| `tricks` (`winetricks`) | Runs `winetricks` for `WINETRICKS_VERBS` or trailing verb arguments. |
| `kill` | Terminates the prefix's `wineserver -k`. |
| `runners` | Lists all discovered system, Lutris, and Steam Proton runners. |
| `doctor` (`info`) | Audits Wine/Proton/umu/winetricks/CDEmu, 32-bit Vulkan ICDs, wrapper DLLs, presets, variants, binary patch state, and `./game.sh` health. |

---

## 4. Wrappers, DirectDraw / Direct3D Layers & Presets

### Glide Wrapper Selection

Pass the wrapper name as a positional token or `--wrapper=<name>`:

| Wrapper | Behavior |
| :--- | :--- |
| `gng` *(default)* | Injects `glide-ng` Win32 `glide*.dll` via `WINEPATH` and auto-binds `./glide-ng.ini` plus the Linux global user INI (`~/.config/glide-ng/glide-ng.ini`) via `GLIDE_NG_GLOBAL_CONFIG`. |
| `nglide` | Injects nGlide DLLs via `WINEPATH`. |
| `dgvoodoo` (`dgv`) | Injects dgVoodoo2 DLLs via `WINEPATH`. |
| `dgvoodoo-napalm` (`napalm`) | Prepends dgVoodoo2 Napalm Glide 3.x ahead of base dgVoodoo2. |
| `native` | No Glide wrapper DLL injection (useful for Direct3D / software comparison baselines). |

### Orthogonal DirectDraw Wrappers (`--ddraw=`)

For hybrid titles whose 2D menus or FMVs use DirectDraw alongside Glide, layer an independent `ddraw.dll` without modifying the game folder:

```bash
./run.sh --preset=hq --ddraw=cnc-ddraw
./run.sh --preset=hq --no-ddraw        # force Wine builtin ddraw.dll
```

Supported values: `builtin`, `cnc-ddraw`, `dgvoodoo`, `dxwrapper`, `ddrawcompat`. Persist a per-game default via `DEFAULT_DDRAW` (or `RUN_DDRAW_<variant>`) in `game.sh`. When `init --catalog=<slug>` copies a catalog title that ships a matching config (`ddraw.ini`, `dgVoodoo.conf`, `dxwrapper.ini`, `DDrawCompat.ini`), `glide-wine` binds it automatically.

### Direct3D Vulkan Translators (`--d3d=`)

For Direct3D comparison baselines or hybrid titles that combine Direct3D with Glide, stage 32-bit `DXVK` or `D7VK` DLLs non-destructively (auto-selecting `x32/` when present and cleaning up staged symlinks on exit):

```bash
./run.sh --d3d=dxvk                    # uses D3D_DXVK_DEFAULT_VERSION, D3D_DXVK_DIR, or latest version
./run.sh --d3d=dxvk@2.6.1              # pin a specific DXVK version directory
./run.sh --d3d=d7vk@1.1                # Direct3D 6/7 via D7VK
./run.sh --no-d3d                      # force Wine builtin Direct3D / WineD3D
```

Supported values: `builtin` (aliases `none`, `native`, `wined3d`), `dxvk[@ver]`, `d7vk[@ver]`. Persist a per-game or per-variant default via `DEFAULT_D3D` or `RUN_D3D_<variant>` in `game.sh`. Host search paths can be configured in `wine-launcher.conf` or via environment variables (`D3D_DIR`, `D3D_DXVK_DIR`, `D3D_DXVK_VERSIONS_DIR`, `D3D_DXVK_DEFAULT_VERSION`, `D3D_D7VK_DIR`, `D3D_D7VK_VERSIONS_DIR`, `D3D_D7VK_DEFAULT_VERSION`).

### INI Presets & Variants

```bash
./run.sh --list-presets
./run.sh --preset=hq                   # loads ./glide-ng.hq.ini
./run.sh --preset=software             # loads ./glide-ng.software.ini

./run.sh --list-variants
./run.sh --variant=1280                # selects RUN_CMD_1280 / RUN_GAMESCOPE_1280 / RUN_ENV_1280
```

### Everyday Overrides

| Flag | Effect |
| :--- | :--- |
| `--gamescope[=WxH\|off]` | Wraps `run` in `gamescope` (e.g., `--gamescope=1024x768`, `--no-gamescope`). |
| `--desktop[=WxH]` | Launches inside a Wine virtual desktop (`explorer /desktop=...`). |
| `--runner=NAME\|PATH` | Selects a specific Wine/Proton runner (`--no-umu` bypasses `umu-run`). |
| `--dll=SPEC` | Appends a `WINEDLLOVERRIDES` entry (repeatable, last-wins deduplication). |
| `--uncap` | Sets `GLIDE_NG_VSYNC=0` and `GLIDE_NG_MAX_FPS=0`. |
| `-w`, `--windowed` | Forces `GLIDE_NG_FULLSCREEN=0`. |
| `--msaa=N` / `--crt[=MODE]` | Overrides MSAA sample count or Hyllian CRT shader mode. |
| `--card=MODEL` / `--tmu-mem=MB` | Overrides emulated 3dfx board profile or per-TMU RAM. |
| `--no-splash` / `--no-cd` | Suppresses the 3dfx startup splash or skips CDEmu mounting. |
| `--dry-run` | Prints the resolved command, Wine environment, and registry preview without mutating files. |

---

## 5. Backend & Host GPU Selection

```bash
./run.sh --vk --preset=hq              # force Vulkan backend
./run.sh --gl --preset=hq              # force OpenGL 3.3 Core (WGL) backend
./run.sh --sw                          # force CPU Software rasterizer
./run.sh --gpu=discrete --preset=hq    # select discrete GPU for glide-ng while keeping gamescope on the display iGPU
```

Supported `--gpu=` values: `default`, `discrete`, `integrated`, `llvmpipe`, `name:<substr>`.

---

## 6. Debugging & Capture Workflows

Built-in `--debug=` scenarios write isolated logs, per-frame CSVs, and snapshots under `./logs/` tagged with wrapper, backend, variant, preset, and optional `--tag=<suffix>`:

| Flag | What It Captures |
| :--- | :--- |
| `--debug` / `--debug=1` / `--debug=perf` | Full HUD (`--hud=all`), per-frame CSV (`./logs/perf_<tag>.csv`), and `INFO` log (`./logs/<tag>.log`). |
| `--debug=2` / `--debug=diag` | Perf scenario + `DEBUG` log level + stdout console mirror. |
| `--debug=3[:A-B]` / `--debug=trace[:A-B]` | Perf scenario + `TRACE` log on `api,lfb,tex,perf` for frames `A–B` (default `100-105`). |
| `--debug=4` / `--debug=visual` | Perf scenario + periodic `FX_GLIDE_SNAPSHOT` captures (`./logs/shots_<tag>/@60+60:15`). |
| `--debug=wsi` | `WSI`/general `DEBUG` log + stdout mirror + windowed mode (`-w`). |

Fine-grained flags can also be combined directly:

```bash
./run.sh --preset=hq --hud=all --debug=1 --uncap --tag=baseline
./run.sh --preset=hq --trace=600-605 --log=trace --tag=tex_trace
./run.sh --preset=hq --snap=logs/shot.ppm@120
```

---

## 7. Authoring `game.sh` & Lifecycle Hooks

A minimal declarative `game.sh`:

```bash
GAME_MEDIA_DIR="${MEDIA_DIR}/MyGame"
WIN_GAME_DIR="MyGame"
RUN_CMD=("GAME.EXE")

DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")
CPU_AFFINITY="0"

CDIMG="${GAME_MEDIA_DIR}/disc2.cue"           # gameplay disc (supports pure Redbook Audio CDs)
INSTALL_CDIMG="${GAME_MEDIA_DIR}/disc1.cue"   # optional install-only data disc (CDIMG_INSTALL also accepted)
CD_METHOD="auto"                              # auto | cdemu | audio | none
PATCH_DIR="${GAME_MEDIA_DIR}/patches"
BINARY_PATCHES=("my-game/fix-name")

INST_CMD=("D:\\SETUP.EXE")                    # leave empty () for host-side post_install() extraction
CONF_CMD=("SETUP.EXE")

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# Optional runtime variants (--variant=1024)
RUN_CMD_1024=("GAME.EXE")
RUN_GAMESCOPE_1024="1024x768"
RUN_ENV_1024=("GLIDE_NG_CARD_MODEL=Voodoo3")
```

### Supported Lifecycle Hooks

Define any of these bash functions in `game.sh`:
- `pre_run()` — runs right before launching `RUN_CMD` (e.g., clearing sticky driver caches like *Turok 2*'s `data/config.ned` or syncing variant registry keys).
- `post_install()` — runs after `INST_CMD` (or standalone when `INST_CMD=()` for host-side CD copy / `unshield` unpacking).
- `pre_patch()` / `post_patch()` — run around `PATCH_CMD` during `./run.sh patch` (and automatically at the end of `./run.sh install`).

### Built-In Helper Functions for Hooks

| Helper | Purpose |
| :--- | :--- |
| `extract_patch <archive> <dest>` | Unpacks `.zip`, `.rar`, `.7z`, `.tar.*`, and `.exe` patch archives cleanly. |
| `extract_inno <exe> <dest>` | Unpacks Inno Setup installers via `innoextract`. |
| `extract_installshield <cab> <dest>` | Unpacks InstallShield cabinets via `unshield`. |
| `extract_iso <img_or_iso> <dest>` | Extracts files from disc images host-side. |
| `merge_tree_ci <src> <dest>` | Case-insensitive directory merge (prevents duplicate `GAME.EXE` vs. `game.exe` files on Linux filesystems). |
| `strip_glide_dlls [-r] <dir>` | Removes stale bundled `glide*.dll` copies so `WINEPATH` wrapper switching always takes effect. |
| `set_ini_key <file> <section> <key> <val>` | Updates an INI key in-place (creating section/key if absent). |
| `apply_binary_patch <spec> <target>` | Invokes `scripts/apply_catalog_patch.py` with SHA-256 verification and `.orig` backup. |
| `to_win_path <linux_path>` | Converts a Linux path to a Wine `Z:\...` path. |

---

## 8. Related Guides

- [DOSBox Glide Launcher (`glide-dosbox`)](dosbox-launcher.md) — companion launcher for DOS/32 Glide titles.
- [Configuration & Environment Variables](configuration.md) — complete `glide-ng.ini` and `GLIDE_NG_*` reference.
- [Troubleshooting Guide](troubleshooting.md) — cross-referenced symptoms and solutions for Win32/Wine, Gamescope, mouse grab, 16-bit installers, and Audio CDs.
- [Compatibility Catalog](../catalog/README.md) — validated `game.sh` recipes, drop-in presets, and binary patch specs.
