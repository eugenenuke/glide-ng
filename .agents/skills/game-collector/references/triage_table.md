# Quick Triage Table (`glide-ng` Boot, Audio, Visual & WSI Fixes)

Load this reference **only** when a game fails to launch, crashes, freezes, renders blank/wrong, or has window/input quirks. Keep testing to **one knob at a time** so `log_summary.md` isolates the exact fix.

> All `GLIDE_NG_*` / `FX_GLIDE_*` / `SST*` variable names below match `include/glide_ng/env_vars.h` and `glide-ng.ini.example`.

---

## 1. Startup, Detection & Linkage Issues

| Symptom | Likely Cause | Fix / Probe |
| :--- | :--- | :--- |
| No `glide-ng.log` written at all | Wrong DLL/OVL loaded, Wine loading builtin/OEM DLL, or statically linked DOS binary | **Wine:** `WINEDLLOVERRIDES="glide,glide2x,glide3x=n"`. Move/rename any stale `glide*.dll` or `nGlide` copies inside the game folder or `Drivers/`/`System/`. **DOSBox:** verify `[glide]` / `glide=true` (or `glide=emu`) and drop `glide-ng`'s `GLIDE2X.OVL` inside the game folder. |
| `glide_recon.py` reports **static `sst1Init`** DOS binary (no `GLIDE2X.OVL` string) | Early 1996–1997 DOS build with Glide statically linked inside the `.exe` | Check for a newer official/fan patch using `GLIDE2X.OVL` (e.g., *Descent II* Release 6, *Tomb Raider* 3dfx, *Blood* dynamic). Otherwise requires low-level MMIO/register emulation (DOSBox-X/PCem), not a high-level Glide OVL wrapper. |
| Wrong version banner inside `glide-ng.log` (`Wrapper Build` mismatch) | Stale system library (`libglide2x.so` / `glide2x.dll`) shadowing updated build | Confirm `Loaded Module` path in the log banner (`summarize_log.py`). Check `LD_LIBRARY_PATH` (Linux) or remove older DLL copies. |
| `"3dfx card not found"` / `"Unsupported Voodoo board"` | Game probes exact `grSstQueryHardware()` board/type or old API version | Probe **`GLIDE_NG_CARD_MODEL=voodoo1`** (`VoodooGraphics`, API `2.48`), **`voodoo2`** (`2.56`), **`voodoo3`**, or **`voodoo5`** (`3.10`). On Voodoo2 checks that reject SST-1 fallback, set **`FX_GLIDE_REPORT_REAL_HW=1`** *(note: authentic 3dfx `!= NULL` rule — **unset** completely to disable; `=0` still enables!)*. |
| Game asks for **Glide 2.11** (`glide.dll` / `libglide.so`) | Early 1996–1997 title importing `glide.dll` rather than `glide2x.dll` | Place `glide-ng`'s `glide.dll` beside the executable and override `WINEDLLOVERRIDES="glide=n"`. Pair with `card_model = voodoo1` and `api_version = 2.11` (or `2.43`). |
| Game asks for **`Banshee`/`Rush`** quirks (`grSstQueryHardware` Rush ID) | Older title expecting SST-96 | Try `GLIDE_NG_CARD_MODEL=rush` or **`FX_GLIDE_EMUL_RUSH=1`**. |
| Game opens and immediately closes/re-opens the window cleanly mid-startup or crashes on 2nd `grSstWinOpen` | Redundant reopen inside same process | Test **`FX_GLIDE_IGNORE_REOPEN=1`** (or INI `ignore_reopen = true`). |
| Game detects too much FBI/TMU RAM and overflows signed 16/32-bit int checks | Classic DOS/Win32 binary expects 2–4 MB FBI/TMU memory | Lower memory caps: **`GLIDE_NG_FBI_MEM_MB=4`**, **`GLIDE_NG_TMU_MEM_MB=4`**, **`GLIDE_NG_TMU_COUNT=1`** (or `2`). |
| **Wine / DirectDraw black/crash** before Glide initializes | Wine's OpenGL/Vulkan D3D shim colliding with the embedded Glide window | In the Wine prefix registry (`wine regedit`), set `HKCU\Software\Wine\Direct3D\renderer` = **`no3d`** (disables hardware D3D on older DirectDraw menus; note exact impact in `NOTES.md`). |
| **DOSBox crash / DPMI page fault / OOM** on startup | Extender (`DOS/4GW`, `CauseWay`, `DOS/32A`) conflict with EMS or >16–32 MB RAM | Inside `dosbox.conf`: set `memsize=16` (or `32`), **`ems=false`**, `xms=true`. If `DOS/4GW` crashes or stalls, test swapping in `DOS/32A` cleanly on a separate run without overwriting the original `.exe`. |
| **3dfx OpenGL ICD (`r_glDriver`) crashes standalone** (*Quake III Arena*, `Q3_Motion_Blur`) | Loaded desktop `3dfxOGL.dll` (queries private Banshee/Voodoo3/5 driver extensions) or hit Wine `DirectDrawCreate` loader-lock deadlock | Use standalone **`3dfxVGL.dll`** (Voodoo2 `3.02.02` reference driver) and set `HKCU\Software\Wine\Direct3D` `csmt=0` (`REG_DWORD`) + `renderer=no3d` (`REG_SZ`) inside an **isolated** Wine prefix. |
| **3dfx MiniGL `wglCreateContext failed`** (*GLQuake*, *Quake II*) | Early 1997 MiniGL (`1.00`/`1.10`) strictly checks for SST-1 (`VoodooGraphics`) | Set `card_model = VoodooGraphics` (`api_version = 2.48`), or upgrade to **MiniGL `1.49`** to unlock `Voodoo2` dual-TMU (`GL_SGIS_multitexture`) and resolutions up to `1600×1200`. |
| **`glide2_info.exe` / `glide3_info.exe` reports `glide-ng` when testing `nGlide` / `dgVoodoo2`** | Running the `.exe` from `build_release/win32/bin/` lets adjacent `glide-ng` DLLs shadow `WINEPATH` | Copy only the `.exe` into a clean temp directory with no adjacent `glide*.dll` before setting `WINEPATH` + `WINEDLLOVERRIDES="glide,glide2x,glide3x=n"`. |
| 16-bit installer (`SETUP.EXE`, InstallShield 3/5, Wise, or 16-bit RTPatch) crashes `winevdm.exe` on pure-WoW64 Wine 10 | Missing 16-bit WoW64 support in pure-WoW64 builds | Inspect disc/archive read-only (`scripts/dos_diag.py disc ls`, `file`) and unpack natively in `game.sh` `post_install()` using `glide-wine` helpers (`extract_iso`, `extract_installshield`, `extract_inno`, `merge_tree_ci`), or specify a multilib Wine runner (`--runner=<multilib-wine>`) when a Win16 binary-delta patcher cannot be unpacked natively. |
| `"Out of memory"` / `"Need at least N MB RAM"` on modern host (`>2 GB RAM`) | Signed 32-bit `GlobalMemoryStatus()` overflow in Win95 binary | Check `apply_catalog_patch.py --list` or author a declarative PE patch clamping `dwTotalPhys` / `dwAvailPhys` (see *Time Warriors* / *Longbow 2*). |
| 2D DirectDraw menu crashes, flickers, or loses palette under Wine `ddraw` | Wine's builtin DirectDraw shim mismatches legacy 8-bit/16-bit surface behavior | Test `glide-wine` **`--ddraw=cnc-ddraw`** (`DEFAULT_DDRAW="cnc-ddraw"`) with a tuned `ddraw.ini` (staged transiently beside the target `.exe` so it does not pollute the prefix). |
| Crash or black screen right after startup splash closes | App calls `grSstWinClose()` + `grSstWinOpen()` on the same HWND, colliding with Win32 overlay | Set **`win32_overlay = false`** in `glide-ng.ini` (or `GLIDE_NG_WIN32_OVERLAY=0`) to bind GPU presentation directly to the host HWND (see *Formula 1*). |

---

## 2. Black Screen, Stale Menus, Windowing & Fullscreen

| Symptom | Likely Cause | Fix / Probe |
| :--- | :--- | :--- |
| Blank/black menu that only appears after pressing a key or moving the mouse | Direct front-buffer writes without `grBufferSwap` | Record a lightweight front-buffer log (`GLIDE_NG_LOG_LEVEL=trace GLIDE_NG_LOG_CATEGORIES=lfb,wsi,api`) and test across **`vulkan`**, **`opengl_es`**, and **`software`** to verify `FrontBufferFlushTimer` / swap cadence. |
| Black screen with audio playing (`Wayland` / `X11`) | Compositor surface mismatch or EGL/Vulkan host window loss | Test `GLIDE_NG_FULLSCREEN=0` (windowed), then try **`SDL_VIDEODRIVER=x11`** (under Wayland/XWayland for DOSBox). Verify with `software` backend to isolate WSI vs rendering. |
| Wine fullscreen grabs/misaligns, loses focus on `Alt+Tab`, or stretches awkwardly | Unmanaged host fullscreen or desktop scaling | Launch inside a virtual desktop: `wine explorer /desktop=Game,800x600 ./GAME.EXE` (or `--wine-desktop 800x600` in `gen_launchers.py`), and test **`GLIDE_NG_FULLSCREEN=0`**. |
| `Alt+Tab` or DOSBox resolution switch hangs | Video mode transitions inside strict FIFO vsync | Try `GLIDE_NG_VSYNC=false` with `GLIDE_NG_MAX_FPS=60` (and inspect a `GLIDE_NG_LOG_CATEGORIES=wsi,general` debug log). |
| `640×480` Win95 GDI/DirectDraw shell shrinks to a tiny corner on HiDPI or after `Alt+Tab` | Bare Wayland/X11 host scaling without integer/aspect compositor framing | Use `glide-wine` **`DEFAULT_GAMESCOPE="640x480"`** (`--gamescope=640x480`) rather than `--no-gamescope`. Note: `--desktop=800x600` does **not** override an `.exe` calling `IDirectDraw::SetDisplayMode(640, 480, 8)`. |
| Win32 `SetMenu()` bar invisible inside Gamescope, client area shifted ~19 px upward, mouse hover flip-flops (while `Alt+<key>` still opens menus) | Proton / `wine-cachyos` `win32u.so` `steamcompmgr` patch skips `DefWindowProc(WM_NCCALCSIZE)` for non-allowlisted `SteamGameId`s | Do **not** retry `--desktop` or spoof `SteamGameId`. Hook `WM_NCCALCSIZE` (`0x83`) with a PIC handler checking `GetWindowLongA(hWnd, GWL_ID) != 0` and reserving `GetSystemMetrics(SM_CYMENU)` (see [`win32_wine_patching.md`](win32_wine_patching.md)). |
| 8-bit palettized GDI shell renders solid black on 24/32-bit desktop (`CreateDIBSection` with `DIB_PAL_COLORS`) | Modern 24/32-bit Wine surface ignores 8-bit logical palette indirection | Patch `CreateDIBSection` usage flag from `DIB_PAL_COLORS (1)` to `DIB_RGB_COLORS (0)` and call `SetDIBColorTable()` on palette upload (see *MechWarrior 2: 3Dfx Edition*). |

---

## 3. Visual Glitches, Gamma & Quick A/B Probes

Run these **three cheap yes/no toggles** right away and include the answers in the bug report:

1. **Backend A/B:** Compare `vulkan` (`msaa=1`) vs **`opengl_es`** vs **`software`** (reference rasterizer).
   - Wrong on **one** GPU backend only → backend bug (shader/state/MSAA/sync).
   - Wrong on **all three** (including `software`) → shared Glide core / app state / vertex layout bug.
2. **Texture bypass:** **`SST_TEXMAP_DISABLE=1`** — checks whether the artifact comes from texture upload/filtering/chroma-key vs vertex geometry/combiner color.
3. **Bounds check:** **`FX_GLIDE_BOUNDS_CHECK=1`** — checks `glide-ng.log` for `[WARN] [BoundsCheck]` (`NaN`, `Inf`, huge `x/y`, or bad `oow`).

| Symptom | Likely Cause | Fix / Probe |
| :--- | :--- | :--- |
| Scene is too dark / washed out | Authentic CRT gamma difference or ignored app gamma ramp | Tune **`SST_GAMMA=1.7`** (typical classic 3dfx desktop value, try `1.3`–`1.7`). To ignore broken app gamma ramps: **`FX_GLIDE_USE_APP_GAMMA=0`**. |
| Bright seams / thin tile cracks around UI or 2D sprites on `msaa=4` | MSAA edge sampling against non-coverage-padded 2D UI quads | Switch to **`GLIDE_NG_MSAA=1`** and **`GLIDE_NG_PRESENTATION_FILTER=nearest`** to verify seams disappear. |
| Posterized 16-bit banding in skyboxes / fog | Authentic 16-bit `RGB565` sub-dither emulation | Try **`FX_GLIDE_NO_DITHER_SUB=1`** (clean color precision on Vulkan/GLES HQ preset). |
| Blurry pixel art / fuzzy HUD text | Linear upscaling or forced bilinear | Set **`GLIDE_NG_PRESENTATION_FILTER=nearest`** (and avoid `SSTV2_FORCE_BILINEAR=1`). |
| Tearing / runaway physics / broken cutscenes (`>1000 FPS`) | Uncapped frame rate on fast modern host | Cap with **`GLIDE_NG_MAX_FPS=60`** (or `30` for specific titles) and `GLIDE_NG_VSYNC=true`. |
| Missing `depth` / Z-fighting or excessive sorting flicker | Missing aux buffer or triple-buffer expectation | Check `FX_GLIDE_ALLOC_AUX=1`, `FX_GLIDE_ALLOC_COLOR=2` (or `3` / `SST_TRIPLE_BUFFER=1`). |
| Wrong/inverted palette or garbled textures (`Glide3` VSA-100 titles) | Combined texture UMA mode check | Probe **`FX_GLIDE_TEXTURE_UMA=0`** vs **`1`** under `card_model = voodoo5`. |

---

## 4. Crashes, Hangs & Audio

| Symptom | First Triage Check |
| :--- | :--- |
| Crash or silent exit before/after splash | Add **`GLIDE_NG_NO_SPLASH=1`** to confirm splash isn't crashing; collect **`run_debug_capture`** (`GLIDE_NG_LOG_LEVEL=debug GLIDE_NG_LOG_CONSOLE=1`). On Wine, keep `WINEDEBUG=err+all,fixme-all,+seh,+loaddll`. |
| Sound glitches / hangs inside sound driver | Temporarily launch with the game's **`-nosound`** / disabled audio flag (`recon` text hints) to verify whether the hang is audio-driver or Glide related. |
| Hung loading screen (5–10 s wait) | Note **CPU usage** (`~0%` = deadlock/wait vs `100%` = spin loop), **audio** (silent vs looping vs buzzing), and whether `Esc` / `Alt+Tab` responds. Never kill before grabbing `gdb` thread stacks in **Deep** mode! |
| Crash with Vulkan only (`opengl_es` and `software` OK) | Re-run with **`VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`** (needs distro `vulkan-validationlayers` package). |
| **Upstream Win32 game bug or Wine `TerminateThread` deadlock (Wine Bug 54807)** (*NFS II SE*, *Myth v1.5*) | Game binary bug or unsafe worker-thread teardown unfixable inside `glide*.dll` alone | Check `python3 scripts/apply_catalog_patch.py --list` for an existing SHA-256-verified spec under `docs/catalog/games/<slug>/patches/*.json` (or author a new declarative spec instead of ad-hoc binary-patch scripts). |
| Silent `exit(2)` (`"vdriver error"`) in 1995–1998 Activision Win95 GDI shells | App checks `BitBlt()`/`StretchBlt()` BOOL return against `height` instead of `!= 0` | Patch the `cmp eax, <height>` checks to test non-zero (`test eax, eax`) via a declarative catalog patch (see `mw2shell-*-fix.json`). |
| Hang on audio init (`WOM_OPEN`) or crash on timer callbacks in 1995 Miles `WAIL32.DLL` (`sha256 2a213455...`) | Synchronous `SuspendThread(hMainThread)` self-deadlock on `waveOutOpen` + `__cdecl`/`__stdcall` `ESP` corruption in `TIME_MMSysTimeThread` | Reuse the verified `wail32-wine-timer-fix.json` declarative patch spec (matches exact `orig_sha256`). |
| `--winedebug` trace log only shows `explorer.exe` / stops before the game `.exe` starts | Command piped `| tee log | grep ... | head`, causing `head` to SIGPIPE-kill `tee` early | Redirect the full trace directly to a file (`> ./logs/wine_trace.log 2>&1`) and run `grep`/`head` on the saved file afterward. |
