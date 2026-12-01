---
name: build-and-test
description: Verified CMake build commands, Catch2/CTest execution, benchmarks, Win32/DOS cross-builds, and DOSBox/Wine launch commands for glide-ng.
---

# Workspace Skill: Build, Test & Runtime Verification

Activate this skill whenever configuring CMake, compiling targets, running Catch2 unit tests, running `glide_bench`, or launching standalone demos, Wine, and DOSBox clients.

## 1. Configure & Build

```bash
# Configure Debug or Release (add -G Ninja when available for faster clean/incremental builds)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake -S . -B build_release -DCMAKE_BUILD_TYPE=Release

# Fast Linux-only build (skips MinGW-w64 Win32 cross-build when editing core/backends)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -G Ninja -DGLIDE_BUILD_WIN32=OFF

# Disable precompiled header for <vulkan/vulkan.hpp> if debugging include hygiene / toolchain quirks
cmake -S . -B build -DGLIDE_USE_PCH=OFF

# Build everything (Linux libs, tests, demos, tools + auto Win32 MinGW & DOS Watcom if installed)
cmake --build build -j$(nproc)

# Fast targeted build of Catch2 test suites only
cmake --build build -j$(nproc) --target Glide211WrapperTests Glide2xWrapperTests Glide3xWrapperTests

# Build only 32-bit Win32 DLLs (when MinGW-w64 i686 is installed)
cmake --build build_release -j$(nproc) --target win32_dlls
```

- Core CMake options: `GLIDE_STRICT_WARNINGS` (`ON`), `GLIDE_USE_PCH` (`ON`, precompiles `<vulkan/vulkan.hpp>` for the 7 Vulkan-consuming TUs only), `GLIDE_BUILD_WIN32` (`ON` in `cmake/MinGwWin32.cmake`), `GLIDE_STATIC_CPP_RUNTIME` (`OFF`, enable for portable Linux release binaries), `ENABLE_TELEMETRY` (`OFF`).
- Software rasterizer build sharding (`src/CMakeLists.txt`): splits scalar (`8`), AVX2 (`4`), and AVX-512 (`4`) template instantiations under `GLIDE_RAST_SHARD` for parallel compilation.
- Version decoupling: `tools/gen_version_header.cmake` only forces rebuild of `build_version.h` consumers (`src/core/Logger.cpp`, `src/core/WrapperConfig.cpp`, `tests/glide3/test_glide3_catalog.cpp`, and Win32 `.rc` files), avoiding full-tree recompiles across commits.
- Linux libraries: `<build>/lib/libglide.so`, `<build>/lib/libglide2x.so`, and `<build>/lib/libglide3x.so`.
- Linux tools & tests: `<build>/bin/` (`Glide211WrapperTests`, `Glide2xWrapperTests`, `Glide3xWrapperTests`, `glide2_info`, `glide3_info`, `glide2_bench`, `glide3_bench`, `glide2_envtest`, `glide3_envtest`, `glide2_cube`, `glide3_cube`, `glide2_gears`, `glide3_gears`, demos).
- Auto-built Win32 binaries: `<build>/win32/bin/` (`glide.dll`, `glide2x.dll`, `glide3x.dll`, `glide*_info.exe`, `glide*_bench.exe`, `glide*_envtest.exe`).
- Auto-built DOS/32 binaries (when Open Watcom v2 is installed under `vendor/watcom` or `$WATCOM`): `<build>/dos/` (`glide2x.ovl`, `glide_info.exe`, `glide_bench.exe`, `glide_envtest.exe`).

## 2. Automated Unit Tests (Headless)

Always use canonical `GLIDE_NG_*` environment variables with `GLIDE_NG_HEADLESS=1`:

```bash
# Discover all registered CTest tests (85 tests including GlideDosboxLauncherSmoke and DosDiagToolTests)
ctest --test-dir build -N

# Run all CTest tests in parallel on Software backend
GLIDE_NG_BACKEND=software GLIDE_NG_HEADLESS=1 ctest --test-dir build -j4 --output-on-failure

# Use -j2 when running CTest with Vulkan or OpenGL ES to avoid concurrent GPU context contention
GLIDE_NG_BACKEND=vulkan GLIDE_NG_HEADLESS=1 ctest --test-dir build -j2 --output-on-failure
GLIDE_NG_BACKEND=opengl_es GLIDE_NG_HEADLESS=1 ctest --test-dir build -j2 --output-on-failure

# Run the glide-dosbox launcher, catalog game.sh, and dos_diag.py smoke suites directly
bash tests/scripts/test_glide_dosbox.sh
python3 tests/scripts/test_dos_diag.py -v

# Run Glide 2.11 / 2.x / 3.x Catch2 suites directly
GLIDE_NG_BACKEND=software GLIDE_NG_HEADLESS=1 ./build/bin/Glide211WrapperTests
for be in software opengl_es vulkan; do
  GLIDE_NG_BACKEND=$be GLIDE_NG_HEADLESS=1 ./build/bin/Glide2xWrapperTests
done
GLIDE_NG_BACKEND=software GLIDE_NG_HEADLESS=1 ./build/bin/Glide3xWrapperTests

# Validate catalog presets & version macros
GLIDE_NG_BACKEND=software GLIDE_NG_HEADLESS=1 ./build/bin/Glide3xWrapperTests "[Catalog],[Version]"
```

*(Note: Do **not** set `FX_GLIDE_NO_SPLASH=1` when running the full `Glide2xWrapperTests` suite, as splash animation tests verify startup state. Also note Catch2 v3 treats commas as OR filter separators — match multi-word or comma-containing test names with comma-free substring wildcards like `"*SubstringWithoutComma*"` or `ctest -R`.)*

## 3. Benchmarks & Verification Tools

```bash
# Automated INI / authentic 3dfx env var verification
GLIDE_NG_HEADLESS=1 ./build/bin/glide2_envtest --verify --test-reopen
GLIDE_NG_HEADLESS=1 ./build/bin/glide3_envtest --verify --test-reopen

# Uncapped Release benchmark (Voodoo5, 17 scenes across core, ext, vsa100)
GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=vulkan GLIDE_NG_CARD_MODEL=voodoo5 \
  GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0 \
  ./build_release/bin/glide3_bench --scene all --res 640 --no-hud --seconds 3
```

### Performance Telemetry & Multi-GPU Benchmarking
- **Periodic / Per-Frame Perf Telemetry (`GLIDE_NG_PERF_LOG`):** Set `GLIDE_NG_PERF_LOG=1` for periodic `[PERF]` breakdown summaries or `GLIDE_NG_PERF_LOG=/tmp/perf.csv` for per-frame CSV output. Never collect benchmarks with `GLIDE_NG_LOG_LEVEL=DEBUG` (OpenGL ES runs `checkGLError()` on hot calls only when debug logging is enabled).
- **Adapter / ICD & Shader Rebuild Control:** Use `GLIDE_NG_GPU=default|discrete|integrated|llvmpipe|name:<substr>` to pick the active GPU/adapter across both Vulkan and headless Linux OpenGL ES (which enumerates adapters natively via `EGL_EXT_device_enumeration` without `__EGL_VENDOR_LIBRARY_FILENAMES` overrides; keep `__EGL_VENDOR_LIBRARY_FILENAMES` only for non-headless GLVND/external apps). Run `glslangValidator` (invoked automatically by CMake) when modifying Vulkan GLSL shaders.
- **Cross-Backend Anomaly Triage:** When benchmarking across `vulkan`, `opengl_es`, and `software`, compare `Avg ms`, `P50 ms`, and `P99 ms` (using default adaptive warmup or explicit `--warmup <N>`). Flag and investigate any scene where a GPU backend is on par with or slower than `software`, or where `vulkan` and `opengl_es` diverge sharply on the same adapter.
- **Isolated Perf Validation:** Reproduce DOSBox/game bottlenecks as focused native `glide_bench` scenes where practical, capture a baseline, and confirm each optimization sequentially with a targeted single-scene benchmark (`--scene <name>`) before moving to the next fix.
- **Thermal Stability & OpenGLide A/B Hygiene:** Record the active host CPU power/frequency cap (for example, a pinned balanced cap preventing transient boost + STAPM throttling) whenever saving reference benchmark baselines. When A/B benchmarking against OpenGLide on Linux, do not assume `/usr/lib/libglide2x.so` is OpenGLide (it may be an installed copy of `glide-ng`); explicitly `LD_PRELOAD` the target OpenGLide `.so` (e.g. `vendor/refs/openglide/.libs/libglide2x.so`) with `vblank_mode=0 __GL_SYNC_TO_VBLANK=0` and confirm the loaded library from startup output.

## 4. Running Standalone Demos, DOSBox & Wine

- **Prefer `./run.sh` CLI flags over raw `GLIDE_NG_*` / `WINEDEBUG` env vars** whenever a game directory uses `glide-dosbox` or `glide-wine` (`./run.sh`): flags are shorter, have Bash completion, and auto-isolate logs/CSVs under `./logs/` (`--vk`/`--gl`/`--sw`, `--gpu=`, `--uncap`, `--perf`, `--hud`, `--log=`, `--log-file=`, `--tag=`, `--console`, `--trace=A-B`, `--snap=`, `--debug=1|2|3|4|wsi`, `--card=`, `--msaa=`, `--crt=`, `--no-splash`, `-w`, `--preset=`, `--variant=`, `--gamescope=`, `--winedebug=`). Only prepend raw `GLIDE_NG_*` env vars for knobs without a CLI flag (e.g. `GLIDE_NG_LOG_CATEGORIES=`, `GLIDE_NG_WIN32_OVERLAY=0`, `GLIDE_NG_PRESENTATION_FILTER=linear`).

```bash
# Standalone Linux demo (hWnd == 0)
GLIDE_NG_BACKEND=vulkan GLIDE_NG_HUD=fps,backend ./build_release/bin/glide3_cube

# Enable verbose wrapper logging (outputs to ./glide-ng.log and stdout)
GLIDE_NG_LOG_LEVEL=debug GLIDE_NG_LOG_CONSOLE=1 ./build_release/bin/glide3_cube

# Run with Vulkan validation layers
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation GLIDE_NG_BACKEND=vulkan ./build/bin/glide3_cube

# Launch DOSBox-X against build_release/lib
LD_LIBRARY_PATH="$PWD/build_release/lib:${LD_LIBRARY_PATH:-}" \
  GLIDE_NG_BACKEND=vulkan dosbox-x -conf dosbox.conf

# Or manage DOS titles via glide-dosbox (auto-discovers build_release/ or build/ libs + OVL)
./tools/glide-dosbox/glide-dosbox doctor
./tools/glide-dosbox/glide-dosbox init --game-dir=/path/to/game --catalog=tomb-raider --cdimg=/path/to/disc.cue --media-dir=/path/to/media --dos-dir=TOMBRAID
./run.sh --list-presets
./run.sh --dry-run
./run.sh --vk --debug=1 --gpu=default
./run.sh --gl --msaa=4 --variant=<name>
./run.sh --preset=hq --crt=auto --debug=1
./run.sh --no-exit              # keep DOS prompt open after game exits
./run.sh shell --cd --exit      # interactive shell (pass --exit to auto-exit after --exec)

# Launch Win32 title under Wine (with glide.dll/glide2x.dll/glide3x.dll next to the .exe)
WINEDLLOVERRIDES="glide,glide2x,glide3x=n" GLIDE_NG_BACKEND=vulkan wine ./game.exe
```

## 5. ABI Symbol Verification (After Frontend Refactors)

```bash
# Expected defined Glide export counts: libglide.so=161, libglide2x.so=152, libglide3x.so=129
nm -D --defined-only build/lib/libglide.so   | awk '$2=="T"{print $3}' | grep -E '^(gr|gu|ConvertAndDownloadRle|setConfig)' | sort
nm -D --defined-only build/lib/libglide2x.so | awk '$2=="T"{print $3}' | grep -E '^(gr|gu|ConvertAndDownloadRle|setConfig)' | sort
nm -D --defined-only build/lib/libglide3x.so | awk '$2=="T"{print $3}' | grep -E '^(gr|gu|setConfig)' | sort
```
