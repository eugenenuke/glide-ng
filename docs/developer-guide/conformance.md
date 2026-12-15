# 3dfx Glide Conformance Suite & Reference Matrix

The **`glide_conformance`** tool is a standalone, self-contained C99 conformance and differential-verification suite for **3dfx Glide 2.x** and **Glide 3.x** drivers, wrappers, and hardware emulators. It requires zero external assets—all geometry, textures, mipmaps, palettes, compressed blocks, `.3df` files, and fog tables are procedurally generated at runtime—and runs natively on **Linux**, **Windows 98–11 / Wine**, and **MS-DOS (DOS/32 CauseWay)**.

---

## 1. Binary & Target Matrix

| Platform | Binary | Target API | Loader / Linkage | Release Archive Path (`tools.zip`) |
| :--- | :--- | :--- | :--- | :--- |
| **Linux x86_64** | `glide211_conformance` | Glide 2.11 (`libglide.so`) | Direct ELF linkage + `dlsym(RTLD_DEFAULT, ...)` | `linux-x86_64-*/glide211_conformance` |
| **Linux x86_64** | `glide2_conformance` | Glide 2.x (`libglide2x.so`) | Direct ELF linkage + `dlsym(RTLD_DEFAULT, ...)` | `linux-x86_64-*/glide2_conformance` |
| **Linux x86_64** | `glide3_conformance` | Glide 3.x (`libglide3x.so`) | Direct ELF linkage + `grGetProcAddress()` + `dlsym` | `linux-x86_64-*/glide3_conformance` |
| **Win32 (Win98–11 / Wine)** | `glide211_conformance.exe` | Glide 2.11 (`glide.dll`) | 32-bit PE (`i586`, classic `MSVCRT.DLL`, `LoadLibraryA`) | `win32/glide211_conformance.exe` |
| **Win32 (Win98–11 / Wine)** | `glide2_conformance.exe` | Glide 2.x (`glide2x.dll`) | 32-bit PE (`i586`, classic `MSVCRT.DLL`, `LoadLibraryA`) | `win32/glide2_conformance.exe` |
| **Win32 (Win98–11 / Wine)** | `glide3_conformance.exe` | Glide 3.x (`glide3x.dll`) | 32-bit PE (`i586`, classic `MSVCRT.DLL`, canonical 3dfx implib) | `win32/glide3_conformance.exe` |
| **MS-DOS (DOS/32 CauseWay)** | `glide_conformance.exe` | Glide 2.x (`GLIDE2X.OVL`) | Dynamic LE overlay loader (`tools/common/glide2_dos_ovl.h`) | `dos/glide_conformance.exe` |

> [!NOTE]
> Win32 C99 tools (`glide{2,3}_{info,bench,envtest,conformance}.exe`) link against classic `MSVCRT.DLL` (`-mcrtdll=msvcrt-os -march=i586`) with zero UCRT (`api-ms-win-crt-*`) dependencies so they execute natively on Windows 98 / ME / 2000 / XP as well as modern Windows and Wine. Glide 3.x never shipped an official MS-DOS `GLIDE3X.OVL`, so DOS builds target Glide 2.x only.

---

## 2. Running the Suite

### Standalone Execution

```bash
# Headless Glide 2.x and Glide 3.x Voodoo5 conformance against glide-ng
GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=software ./build/bin/glide2_conformance -v
GLIDE_NG_HEADLESS=1 GLIDE_NG_CARD=Voodoo5 GLIDE_NG_BACKEND=vulkan ./build/bin/glide3_conformance -v

# Run specific suites or filter by test ID substring, emitting JSON & Markdown reports
./build/bin/glide3_conformance --suite tex,ext --json report.json --md report.md

# Isolate a crashing wrapper call without aborting the remaining tests
./build/bin/glide2_conformance --fail-tests=state.win_reopen,colorfmt.abgr_rgba_bgra
./build/bin/glide3_conformance --blocklist wrapper_blocklist.txt --json report.json
```

### CLI Options

| Flag | Description |
| :--- | :--- |
| `--list` | Print all registered test IDs, suites, and titles without opening a Glide window. |
| `--suite <list>` | Comma-separated subset of suites (`abi`, `state`, `gu`, `raster`, `depth`, `alpha`, `combine`, `fog`, `lfb`, `tex`, `ext`, or `all`). |
| `--filter <substr>` | Run only tests whose ID contains `<substr>`. |
| `--fail-tests <list>` | Comma-separated test IDs recorded as `FAIL` without executing (crash/hang guard). |
| `--blocklist <file>` | File listing one `test_id[: reason]` per line (`#` comments ignored); matching tests are recorded as `FAIL` without executing. |
| `--strict` | Treat `WARN` outcomes as `FAIL`. |
| `-v`, `--verbose` | Print `Expected` and `Source` metadata for every `FAIL`, `WARN`, and `BLOCKED` test on stdout. |
| `--json <file>` | Write structured JSON report (`version`, `hardware`, `caps`, `summary`, and per-test `expected` / `observed` / `source_of_truth` / `probe_sig`). |
| `--md <file>` | Write Markdown summary table + `## Discrepancy Audit` section. |
| `--dump-fail-ppm [dir]` | Save backbuffer `.ppm` captures when pixel-oracle tests fail. |
| `--pause` | Wait for a keypress before exiting (useful on MS-DOS / Windows 98 consoles). |

### CTest & Multi-Wrapper Matrix Runner

All three suites (`Glide211Conformance`, `Glide2Conformance`, and `Glide3ConformanceVoodoo5`) are registered in CTest (see [Testing & Verification](testing.md)):

```bash
GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=software ctest --test-dir build -R Conformance --output-on-failure
```

To benchmark multiple local wrappers and emulators side by side with per-target process timeouts and blocklists, use [`scripts/run_conformance_matrix.py`](../../scripts/run_conformance_matrix.py):

```bash
python3 scripts/run_conformance_matrix.py --timeout=45 --out-md conformance_matrix.md
```

---

## 3. Test Suite Catalog & Public API Coverage

The suite contains **37 tests** for Glide 2.11, **126 tests** for Glide 2.x, and **139 tests** for Glide 3.x organized across 11 suites:

- **Preflight Gate (`lfb.readback_preflight`):** Verifies backbuffer LFB readback before running pixel-oracle tests. If clear-only readback returns `0x0000` (e.g., Vulkan/DXVK wrappers that lazily defer `grBufferClear` until a draw call), preflight probes a drawn magenta quad and records `WARN` while allowing pixel tests to proceed. If both fail, pixel-oracle tests are marked `BLOCKED`.
- **Two-Pass Execution:** Destructive lifecycle tests (`abi.gamma_correction_rgb`, `state.win_reopen`, `colorfmt.abgr_rgba_bgra`, `lfb.origin_lower_left`) execute in Pass 2 at the end of the run so they cannot corrupt state or window handles for earlier tests.

| Suite | G2.11 | G2 Tests | G3 Tests | Scope & Primary Authoritative Sources |
| :--- | :---: | :---: | :---: | :--- |
| **`abi`** | 7 | 9 | 11 | Public export inventory (`abi.export_coverage`, `abi.optional_exports`), version/hardware strings, board/TMU/RAM invariants, `640×480` dimensions, TMU address alignment (`total_mem - SST_TEXTURE_ALIGN`), `grTexCalcMemRequired` (`8 B` SST-1/CVG and `16 B` H3+/VSA-100 alignment), `guFogTableIndexToW` / `guFogGenerateExp`, `guGammaCorrectionRGB` (Pass 2), plus G3 `grQueryResolutions` / `grReset` and `grLoadGammaTable` / `grGetGammaTableExt`. *Sources: Glide 2.11/2.4/3.0 Ref Manuals, `sst1`/`cvg`/`h5` `glide.def` & `g3x.def`.* |
| **`state`** | 3 | 7 | 9 | `grGlideGetState` / `grGlideSetState` round-trip (incl. full pipeline round-trip), `grDisableAllEffects`, `grSstWinClose` → `grSstWinOpen` reopen, `grRenderBuffer(FRONTBUFFER)` draw, swap & stats, `ABGR`/`RGBA`/`BGRA` channel packing, G2.11 `grSstPassthruMode`, plus G3 `grGlideGet/SetVertexLayout` and `grSelectContext` / `grTBufferWriteMaskExt` / `grAlphaControlsITRGBLighting`. |
| **`gu`** | 6 | 7 | 1 | All 17 `guColorCombineFunction` modes (`0..16`), all 4 `guAlphaSource` modes (`0..3`), all 11 `guTexCombineFunction` modes (`0..10`), `guTex*` heap allocator lifecycle, `guEndianSwap*` / `guTexChangeAttributes` / `guTexDownloadMipMapLevel` / `guFbWrite/ReadRegion`, and `guFogGenerateLinear` / `guFogGenerateExp2`. |
| **`raster`** | 5 | 17 | 21 | `grBufferClear` + `grColorMask` (incl. `depthMask`), clip-scissored clears, flat & Gouraud triangles, half-open `[min, max)` `grClipWindow` (triangles, lines & points), CW/CCW `grCullMode`, 5-vertex polygons, indexed & indirect vertex arrays / strips / fans, points & lines (upper-left & lower-left), G2 AA primitives & planar/clip utilities, G3 `grStippleMode` / `grStipplePattern`, G3 `GR_CLIP_COORDS` / `grCoordinateSpace` / `grDepthRange` + `grViewport`, `GR_PARAM_PARGB` + `Q0/Q1`, 4×4 Bayer dithering, crack-free shared edges, and degenerate/offscreen guards. |
| **`depth`** | 2 | 7 | 7 | All 8 `grDepthBufferFunction` compare modes, 16-bit W-buffer & OOZ Z-buffer + `grDepthMask(FXFALSE)`, signed `grDepthBiasLevel` polarity (incl. G3 16-bit hardware sign-extension), 4:12 integer W-buffer bias parity with `GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS`, and discard-before-depth ordering. |
| **`alpha`** | 2 | 10 | 10 | Exhaustive `grAlphaTestFunction` modes, exhaustive `grAlphaBlendFunction` matrix (incl. `PREFOG_COLOR`, `DST_ALPHA`, `ONE_MINUS_DST_ALPHA`), `grColorMask` + destination alpha, `grAlphaCombine` advanced modes/inverts, and exact `cOther` `grChromakeyMode` punch-through (constant, iterated, and untextured). |
| **`combine`** | 1 | 7 | 5 | Exhaustive FBI Color/Alpha Combine equations (`ZERO`, `LOCAL`, `LOCAL_ALPHA`, `SCALE_OTHER`, `ADD_LOCAL`, `MINUS_LOCAL`, `BLEND`, `invert`), `GR_COMBINE_LOCAL_DEPTH` in ACU, `LOCAL` / `OTHER_ALPHA` factors, and G2 `grConstantColorValue4` / `grTexCombineFunction(DETAIL/TRILINEAR)`. |
| **`fog`** | 1 | 6 | 4 | 64-entry `grFogTable`, fog table generators & index curve, G2 `GR_FOG_WITH_ITERATED_ALPHA` & `GR_FOG_WITH_ITERATED_Z`, and `GR_FOG_MULT2` / `GR_FOG_ADD2`. |
| **`lfb`** | 6 | 17 | 17 | Preflight gate, `grLfbWriteRegion`/`ReadRegion` RGB565 (incl. padded `dstStride` & `AUXBUFFER` ZA16), `grLfbLock(WRITE_ONLY)` direct write, `555`/`1555`/`888`/`8888`/`565_DEPTH` write modes, negative `src_stride` (565 & 8888), `pixelPipeline=FXTRUE` + `grLfbConstantAlpha` + `grLfbConstantDepth` + color/byte swizzle, `GR_LFBWRITEMODE_ZA16`, `GR_ORIGIN_LOWER_LEFT` (write & read), `pixelPipeline` clip + chromakey, `FRONTBUFFER` read/write, and G2.11 1024-pixel stride `grLfbBegin`/`Get*Ptr`/`BypassMode`. |
| **`tex`** | 4 | 39 | 37 | All uncompressed & alpha formats (`RGB565`/`332`/`1555`/`4444`/`I8`/`8332`/`A8`/`AI44`/`AI88`/`AP88`/`AYIQ8422`), `P_8` palette & dynamic swap + pre-mod chromakey, `grTexDownloadTablePartial`, `YIQ_422` NCC0/NCC1 & `GuNccTable::packed_data[12]`, all 7 aspect ratios, narrow 8-bit LODs, perspective UV, asymmetric S/T `CLAMP`/`WRAP`, `POINT`/`BILINEAR`, mipmap LOD selection / `GR_MIPMAP_DISABLE` / `+2.0` LOD bias / `grTexDetailControl`, `grTexTextureMemRequired` & `grTexDownloadMipMapLevel` `EVEN`/`ODD` parity filtering, split-TMU `EVEN`/`ODD` trilinear + `GR_STWHINT_ST_DIFF_TMU1` UV sharing, 2-TMU & 3-TMU combine chains (all functions, inverts, `MINUS`/`ZERO_OTHER`), per-TMU state isolation, 4-range `grTexMultibaseAddress`, and `.3df` v1.1 loading. |
| **`ext`** | 0 | 0 | 17 | Glide 3.x VSA-100 / Napalm extensions: `DXT1` (opaque & `c0<=c1` 1-bit alpha cutout), `grColorMaskExt`, 8-bit hardware stencil (`PIXEXT`: `REPLACE`/`INCR_CLAMP`/`DECR_CLAMP`/`INVERT`+mask/`zfail`), `DXT3`/`DXT5`, `FXT1` (`CC_CHROMA`), `ARGB_8888` & `YUYV_422`, `512×512` & `1024×1024` large textures + `TEXUMA`, `COMBINE` (`TMU_CCOLOR`, `invert`, `SUB`/`REVSUB` blend ext), `grTextureBufferExt` RTT (incl. top/bottom orientation), `CHROMARANGE` / `TEXCHROMA`, `GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT`, and `GR_TEXFMT_P_8_6666_EXT`. |

### Public ABI Coverage

Audited against [`src/glide2/glide2x.def`](../../src/glide2/glide2x.def) and [`src/glide3/glide3x.def`](../../src/glide3/glide3x.def) (see [API Coverage & ABI](api-coverage.md)):

- **Glide 2.x:** **123 / 149 public exports exercised (`82.6%`)** — ~98% of non-telemetry, non-movie, non-SLI public functions.
- **Glide 3.x:** **114 / 127 public exports exercised (`89.8%`)**.
- Remaining unreferenced symbols are hardware FIFO/performance counters (`grTriStats`, `grSstPerfStats`, `grSstStatus`, `grSstVRetraceOn`, `grCheckForRoom`) and obsolete 3dfx movie/multi-board SLI stubs (`guMovie*`, `guMP*`).

---

## 4. CIS-Like Reporting Schema

Every test case carries static specification metadata in [`tools/glide_conformance/conformance_specs.c`](../../tools/glide_conformance/conformance_specs.c) alongside its runtime measurement:

- **`expected`**: Concise behavioral contract (what compliant 3dfx hardware/drivers must produce).
- **`observed`**: Measured pixel values, register readbacks, return codes, or blocklist reason.
- **`source_of_truth`**: Authoritative citations across 3dfx Reference Manuals, official 3dfx `sst1`/`cvg`/`h3`/`h5` driver sources, and SDK tests.
- **`probe_sig`**: 32-bit FNV-1a hash of sampled pixels for differential comparison across targets.

Markdown reports (`--md`) append a `## Discrepancy Audit (Expected vs. Observed)` section listing only `FAIL`, `WARN`, and `BLOCKED` entries so passing runs remain compact while failures are immediately self-explaining.

---

## 5. Reference Conformance Matrix

Scoring formula: `(PASS + 0.5 × WARN) / (Total - SKIP)`. `WARN` denotes intentional modern-GPU divergences (e.g., 32-bit presentation without 16-bit 4×4 Bayer dithering, deferred-clear preflight, or missing optional extension procs). Because `SKIP` is excluded from the denominator, 1-TMU targets (`SKIP = 12`, e.g., DOSBox-Staging and 86Box SST-1) can show a higher applicable-test percentage than 2-TMU targets (`SKIP = 3`, e.g., DOSBox-X) even while passing fewer total tests (`103/114 = 90.4%` vs. `109/123 = 88.6%`).

> [!NOTE]
> A `100.0%` score for `glide-ng 0.9.6` means all checks currently implemented in this suite pass—it is **not** a claim of 100% bug-free parity with 3dfx silicon across every commercial game. Because this suite is developed alongside `glide-ng`, every test expectation is independently cross-checked against official 3dfx Reference Manuals, `sst1`/`cvg`/`h3`/`h5` driver sources, and authentic 3dfx DOS/Windows 98 drivers on 86Box 7.0 (where authentic drivers pass every check not limited by 86Box's own Voodoo register emulation).

### Tier 1A — Glide 2.x Scoreboard (126 Tests)

| Target | Platform / Driver | Version | Detected Hardware | PASS | WARN | FAIL | SKIP | Score | Notes |
| :--- | :--- | :--- | :--- | ---: | ---: | ---: | ---: | ---: | :--- |
| **`glide-ng 0.9.6` (Vulkan / GLES / Software)** | Linux x86_64 (`libglide2x.so`) | `2.56` | Voodoo2 (CVG) | 125 | 0 | 0 | 1 | **100.0%** | Identical 125/125 across all 3 backends (1 SKIP: 3-TMU on 2-TMU Voodoo2) |
| **`glide-ng 0.9.6` (Win32 Software)** | Wine (`glide2x.dll`) | `2.56` | Voodoo2 (CVG) | 125 | 0 | 0 | 1 | **100.0%** | Verified via Wine |
| **86Box 7.0 + 3dfx Voodoo Graphics** | MS-DOS 6.22 (`GLIDE2X.OVL`) | `2.42` | Voodoo Graphics (SST-1) | 103 | 0 | 11 | 12 | **90.4%** | Authentic 3dfx SST-1 driver (12 Voodoo2+ skips) |
| **DOSBox-Staging** (`voodoo=true`) | DOS/32 (`GLIDE2X.OVL`) | `2.42` | Voodoo Graphics (SST-1) | 103 | 0 | 11 | 12 | **90.4%** | Register-level SST-1 emulation (12 Voodoo2+ skips) |
| **DOSBox-X** (`voodoo=software`) | DOS/32 (`GLIDE2X.OVL`) | `2.42` | Voodoo Graphics (SST-1) | 109 | 0 | 14 | 3 | **88.6%** | Register-level SST-1 emulation |
| **86Box 7.0 + 3dfx Voodoo2** | Windows 98 (`glide2x.dll`) | `2.56.00.0459` | Voodoo2 (CVG) | 108 | 0 | 16 | 2 | **87.1%** | Authentic 3dfx CVG driver |
| **86Box 7.0 + 3dfx Voodoo3 3500** | Windows 98 (`glide2x.dll`) | `2.61.00.0659` | Voodoo3 / VSA-100 (H3+) | 105 | 0 | 19 | 2 | **84.7%** | Authentic 3dfx H3 driver; fails 86Box H3 LFB/NCC/multibase/TMU-invert/detail gaps |
| **dgVoodoo2 2.63** | Wine (`Glide2x.dll`) | `2.43` | Voodoo Graphics (SST-1) | 99 | 1 | 22 | 4 | **81.6%** | Fails `wbuffer_compare_to_bias`, `ncc_packed_data`, mipmap LOD/bias/trilinear, neg-stride LFB |
| **dgVoodoo2 2.8.2** | Wine (`Glide2x.dll`) | `2.43` | Voodoo Graphics (SST-1) | 95 | 1 | 26 | 4 | **78.3%** | Additionally fails `lfb.write_za16_depth` & `lfb.front_buffer_rw` under Wine |
| **gxvk (`devel` `e7bb05e9`)** (DXVK-based) | Wine (`glide2x.dll`) | `2.60` | Voodoo2 (CVG) | 90 | 3 | 31 | 2 | **73.8%** | Passes `wbuffer_compare_to_bias`, `ncc_packed_data`; fails LFB pipeline/formats, `tex.3df_loader` |
| **nGlide 2.10** | Wine (`glide2x.dll`) | `2.60` | Voodoo2 (CVG) | 79 | 2 | 43 | 2 | **64.5%** | Fails `wbuffer_compare_to_bias`, clip/clear, chromakey, mipmap/trilinear, LFB pipeline/aux/origin |
| **gxvk v0.1** (DXVK-based) | Wine (`glide2x.dll`) | `2.43` | 3dfx SST (`type=5`) | 68 | 5 | 42 | 11 | **61.3%** | Defers `grBufferClear` until draw (`WARN` preflight); fails `wbuffer_compare_to_bias`, NCC, mipmap |
| **OpenGLide 0.09rc9 (`qemu-xtra` fork)** | Linux x86_64 (`libglide2x.so`) | `2.45` | Voodoo Graphics (SST-1) | 52 | 1 | 62 | 11 | **45.6%** | Missing W-buffer, fog modes, combiner subtract, mipmap LOD, `ncc_packed_data`, LFB formats |

### Tier 1B — Glide 3.x / VSA-100 Scoreboard (139 Tests)

| Target | Platform / Driver | Version | Detected Hardware | PASS | WARN | FAIL | SKIP | Score | Notes |
| :--- | :--- | :--- | :--- | ---: | ---: | ---: | ---: | ---: | :--- |
| **`glide-ng 0.9.6` (Vulkan / GLES / Software)** | Linux x86_64 (`libglide3x.so`) | `3.10` | Voodoo5 (tm) | 138 | 0 | 0 | 1 | **100.0%** | Identical 138/138 across all 3 backends (incl. all 17 VSA-100 ext tests) |
| **86Box 7.0 + 3dfx Voodoo2** | Windows 98 (`glide3x.dll`) | `3.03.00.0670` | Voodoo2 | 106 | 1 | 15 | 17 | **87.3%** | Authentic 3dfx CVG driver; passes core Glide 3.0 + `FOGCOORD` + `PALETTE6666` |
| **86Box 7.0 + 3dfx Voodoo3 3500** | Windows 98 (`glide3x.dll`) | `3.10.00.0659` | Voodoo3 (tm) | 107 | 1 | 17 | 14 | **86.0%** | Authentic 3dfx H3 driver; passes `wbuffer_compare_to_bias`, `GR_CLIP_COORDS`, `TEXTUREBUFFER` RTT, `GETGAMMA`, `FOGCOORD`, `PALETTE6666` |
| **dgVoodoo2 2.63** | Wine (`Glide3x.dll`, Voodoo2) | `3.10` | Voodoo2 | 89 | 2 | 30 | 18 | **74.4%** | Fails `wbuffer_compare_to_bias`, `ncc_packed_data`, `GR_CLIP_COORDS`, `vertex_layout`, mipmap/trilinear |
| **dgVoodoo2 2.8.2** | Wine (`Glide3x.dll`, Voodoo2) | `3.10` | Voodoo2 | 86 | 2 | 33 | 18 | **71.9%** | Additionally fails `lfb.write_za16_depth` & `lfb.front_buffer_rw` under Wine |
| **gxvk (`devel` `e7bb05e9`)** (DXVK-based) | Wine (`glide3x.dll`) | `3.0` | Voodoo 4 4500 | 84 | 3 | 36 | 16 | **69.5%** | Blocklisted `state.context_and_tbuffer` (access violation in `glide3x.dll`) |
| **dgVoodoo2 2.63 Napalm** | Wine (`Napalm/Glide3x.dll`) | `3.10` | Voodoo2 | 83 | 2 | 36 | 18 | **69.4%** | Exercises Napalm Glide 3.x path under Wine |
| **nGlide 2.10** | Wine (`glide3x.dll`, split run) | `3.10.00.0658` | Voodoo5 (tm) | 86 | 2 | 50 | 1 | **63.0%** | Passes `ncc_packed_data`, `DXT1` opaque, `PIXEXT`/stencil/512; fails `wbuffer_compare_to_bias`, `DXT1` cutout, `RTT` |
| **gxvk v0.1** (DXVK-based) | Wine (`glide3x.dll`) | `3.0` | Voodoo 4 4500 | 39 | 4 | 81 | 15 | **33.1%** | Blocklisted `ext.vsa100_chromarange_texchroma` (access violation); fails `wbuffer_compare_to_bias`, stipple, mipmap, NCC |
| **OpenGLide 0.09rc9 (`qemu-xtra` fork)** *(84-test baseline)* | Linux x86_64 (`libglide3x.so`) | `3.01` | Voodoo Banshee | 23 | 1 | 46 | 14 | **33.6%** | Exports 19 G3 functions as `wrap3x_*` (crashes without 9-test blocklist) |

### Tier 1C — Glide 2.11 Scoreboard (37 Tests)

*(Note: OpenGLide only builds `libglide2x.so` and `libglide3x.so` and does not export the Glide 2.11 `glide.dll` / `grSstOpen` ABI.)*

| Target | Platform / Driver | Version | Detected Hardware | PASS | WARN | FAIL | SKIP | Score | Notes |
| :--- | :--- | :--- | :--- | ---: | ---: | ---: | ---: | ---: | :--- |
| **`glide-ng 0.9.6` (Vulkan / GLES / Software / Wine)** | Linux (`libglide.so`) & Wine (`glide.dll`) | `2.1.1` | Voodoo Graphics (SST-1) | 37 | 0 | 0 | 0 | **100.0%** | Identical 37/37 across all 3 Linux backends and Wine |
| **dgVoodoo2 2.63** | Wine (`Glide.dll`) | `2.11` | Voodoo Graphics (SST-1) | 33 | 0 | 4 | 0 | **89.2%** | Passes fixed-1024-stride LFB, `LOWER_LEFT`, `grSstPassthruMode`, `guTex*` |
| **86Box 7.0 + 3dfx Voodoo Graphics** | Windows 98 (`glide.dll`) | `2.1.1` | Voodoo Graphics (SST-1) | 32 | 0 | 5 | 0 | **86.5%** | Authentic 3dfx `Glide(tm) Version 2.1.1` |
| **dgVoodoo2 2.8.2** | Wine (`Glide.dll`) | `2.11` | Voodoo Graphics (SST-1) | 32 | 0 | 5 | 0 | **86.5%** | Additionally fails `lfb.write_modes_555_888` under Wine |
| **gxvk v0.1** (DXVK-based) | Wine (`glide.dll`) | `2.11` | Voodoo Graphics (SST-1) | 7 | 0 | 1 | 0 | **18.9%** | `grLfbGetReadPtr(BACKBUFFER)` returns `0x0000` (29 pixel tests `BLOCKED`) |
| **gxvk (`devel` `e7bb05e9`)** (DXVK-based) | Wine (`glide.dll`) | `2.11` | Voodoo Graphics (SST-1) | 7 | 0 | 1 | 0 | **18.9%** | `grLfbGetReadPtr(BACKBUFFER)` returns `0x0000` (29 pixel tests `BLOCKED`) |
| **nGlide 2.10** | Wine (`glide.dll`) | `-` | - | 0 | 0 | 0 | 0 | `CRASH` | Access violation (`RC=5`) inside `grSstOpen()` in nGlide `glide.dll` under Wine (before test 1) |

### Key Cross-Wrapper & 86Box Hardware Insights

- **Authentic 3dfx hardware baselines (`86Box 7.0`):** Every core Glide 2.x and Glide 3.0 test passes on authentic 3dfx DOS/Win98 drivers. The remaining 4–5 failures on 86Box (`lfb.write_pipeline_blend`, `lfb.write_pixel_pipeline` clip scissor, `tex.ncc_table_select`, `ext.vsa100_chromarange_texchroma`, and Voodoo3 `lfb.origin_lower_left` read-lock) are isolated to 86Box's Voodoo register emulation (verified against DOSBox-X, DOSBox-Staging, and 3dfx `sst1`/`cvg`/`h3` sources).
- **Voodoo3 (`H3`) vs. Voodoo1/2 (`SST-1`/`CVG`):** Voodoo3 switches `GR_TEXTURE_ALIGN` from `8` bytes to `16` bytes, exposes `TEXTUREBUFFER` RTT and `GETGAMMA`, and passes canonical two-pass `lodBlend=FXTRUE` trilinear blending on both Glide 2.x and Glide 3.x.
- **Modern wrappers (`dgVoodoo2`, `nGlide`, `gxvk`):** High-level wrappers prioritize game workloads over full register-level LFB/mipmap fidelity—most skip negative-stride LFB writes, `AUXBUFFER` `ZA16` depth seeding, `GR_LFB_READ_ONLY` `LOWER_LEFT` flipping, and hardware mipmap LOD bias/two-pass trilinear (`gxvk` also defers `grBufferClear` until the first draw call).
