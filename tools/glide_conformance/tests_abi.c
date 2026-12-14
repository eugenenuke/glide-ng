/*
 * tests_abi.c - ABI, hardware query, memory math, state & lifecycle tests.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"

/* 0. Canonical public export inventory */
static ConfStatus test_abi_export_coverage(ConfContext* ctx) {
#if GLIDE_VERSION == 2
  typedef struct { const char* u; const char* m; const char* p; int req; } Sym2Spec;
  static const Sym2Spec kSyms2[] = {
    { "_GRGLIDEINIT@0", "_grGlideInit@0", "grGlideInit", 1 },
    { "_GRGLIDESHUTDOWN@0", "_grGlideShutdown@0", "grGlideShutdown", 1 },
    { "_GRGLIDEGETVERSION@4", "_grGlideGetVersion@4", "grGlideGetVersion", 1 },
    { "_GRSSTQUERYHARDWARE@4", "_grSstQueryHardware@4", "grSstQueryHardware", 1 },
    { "_GRSSTQUERYBOARDS@4", "_grSstQueryBoards@4", "grSstQueryBoards", 0 },
    { "_GRSSTSELECT@4", "_grSstSelect@4", "grSstSelect", 1 },
    { "_GRSSTWINOPEN@28", "_grSstWinOpen@28", "grSstWinOpen", 1 },
    { "_GRSSTWINCLOSE@0", "_grSstWinClose@0", "grSstWinClose", 1 },
    { "_GRSSTSCREENWIDTH@0", "_grSstScreenWidth@0", "grSstScreenWidth", 1 },
    { "_GRSSTSCREENHEIGHT@0", "_grSstScreenHeight@0", "grSstScreenHeight", 1 },
    { "_GRSSTORIGIN@4", "_grSstOrigin@4", "grSstOrigin", 0 },
    { "_GRSSTSTATUS@0", "_grSstStatus@0", "grSstStatus", 0 },
    { "_GRSSTIDLE@0", "_grSstIdle@0", "grSstIdle", 1 },
    { "_GRBUFFERCLEAR@12", "_grBufferClear@12", "grBufferClear", 1 },
    { "_GRBUFFERSWAP@4", "_grBufferSwap@4", "grBufferSwap", 1 },
    { "_GRRENDERBUFFER@4", "_grRenderBuffer@4", "grRenderBuffer", 1 },
    { "_GRCLIPWINDOW@16", "_grClipWindow@16", "grClipWindow", 1 },
    { "_GRCULLMODE@4", "_grCullMode@4", "grCullMode", 1 },
    { "_GRDITHERMODE@4", "_grDitherMode@4", "grDitherMode", 1 },
    { "_GRCOLORMASK@8", "_grColorMask@8", "grColorMask", 1 },
    { "_GRDEPTHBUFFERMODE@4", "_grDepthBufferMode@4", "grDepthBufferMode", 1 },
    { "_GRDEPTHBUFFERFUNCTION@4", "_grDepthBufferFunction@4", "grDepthBufferFunction", 1 },
    { "_GRDEPTHMASK@4", "_grDepthMask@4", "grDepthMask", 1 },
    { "_GRDEPTHBIASLEVEL@4", "_grDepthBiasLevel@4", "grDepthBiasLevel", 0 },
    { "_GRCOLORCOMBINE@20", "_grColorCombine@20", "grColorCombine", 1 },
    { "_GRALPHACOMBINE@20", "_grAlphaCombine@20", "grAlphaCombine", 1 },
    { "_GRALPHABLENDFUNCTION@16", "_grAlphaBlendFunction@16", "grAlphaBlendFunction", 1 },
    { "_GRALPHATESTFUNCTION@4", "_grAlphaTestFunction@4", "grAlphaTestFunction", 1 },
    { "_GRALPHATESTREFERENCEVALUE@4", "_grAlphaTestReferenceValue@4", "grAlphaTestReferenceValue", 1 },
    { "_GRCONSTANTCOLORVALUE@4", "_grConstantColorValue@4", "grConstantColorValue", 1 },
    { "_GRCHROMAKEYMODE@4", "_grChromakeyMode@4", "grChromakeyMode", 1 },
    { "_GRCHROMAKEYVALUE@4", "_grChromakeyValue@4", "grChromakeyValue", 1 },
    { "_GRFOGMODE@4", "_grFogMode@4", "grFogMode", 1 },
    { "_GRFOGCOLORVALUE@4", "_grFogColorValue@4", "grFogColorValue", 1 },
    { "_GRFOGTABLE@4", "_grFogTable@4", "grFogTable", 1 },
    { "_GRDRAWTRIANGLE@12", "_grDrawTriangle@12", "grDrawTriangle", 1 },
    { "_GRDRAWPOINT@4", "_grDrawPoint@4", "grDrawPoint", 0 },
    { "_GRDRAWLINE@8", "_grDrawLine@8", "grDrawLine", 0 },
    { "_GRDRAWPOLYGON@12", "_grDrawPolygon@12", "grDrawPolygon", 0 },
    { "_GRDRAWPOLYGONVERTEXLIST@8", "_grDrawPolygonVertexList@8", "grDrawPolygonVertexList", 1 },
    { "_GRAADRAWTRIANGLE@24", "_grAADrawTriangle@24", "grAADrawTriangle", 0 },
    { "_GRAADRAWLINE@8", "_grAADrawLine@8", "grAADrawLine", 0 },
    { "_GRAADRAWPOINT@4", "_grAADrawPoint@4", "grAADrawPoint", 0 },
    { "_GRGLIDEGETSTATE@4", "_grGlideGetState@4", "grGlideGetState", 0 },
    { "_GRGLIDESETSTATE@4", "_grGlideSetState@4", "grGlideSetState", 0 },
    { "_GRDISABLEALLEFFECTS@0", "_grDisableAllEffects@0", "grDisableAllEffects", 1 },
    { "_GRGAMMACORRECTIONVALUE@4", "_grGammaCorrectionValue@4", "grGammaCorrectionValue", 0 },
    { "_GRGLIDESHAMELESSPLUG@4", "_grGlideShamelessPlug@4", "grGlideShamelessPlug", 0 },
    { "_GRSPLASH@20", "_grSplash@20", "grSplash", 0 },
    { "_GRHINTS@8", "_grHints@8", "grHints", 0 },
    { "_GRTEXMINADDRESS@4", "_grTexMinAddress@4", "grTexMinAddress", 1 },
    { "_GRTEXMAXADDRESS@4", "_grTexMaxAddress@4", "grTexMaxAddress", 1 },
    { "_GRTEXCALCMEMREQUIRED@16", "_grTexCalcMemRequired@16", "grTexCalcMemRequired", 1 },
    { "_GRTEXTEXTUREMEMREQUIRED@8", "_grTexTextureMemRequired@8", "grTexTextureMemRequired", 1 },
    { "_GRTEXDOWNLOADMIPMAP@16", "_grTexDownloadMipMap@16", "grTexDownloadMipMap", 1 },
    { "_GRTEXDOWNLOADMIPMAPLEVEL@32", "_grTexDownloadMipMapLevel@32", "grTexDownloadMipMapLevel", 0 },
    { "_GRTEXDOWNLOADMIPMAPLEVELPARTIAL@40", "_grTexDownloadMipMapLevelPartial@40", "grTexDownloadMipMapLevelPartial", 0 },
    { "_GRTEXDOWNLOADTABLE@12", "_grTexDownloadTable@12", "grTexDownloadTable", 1 },
    { "_GRTEXDOWNLOADTABLEPARTIAL@20", "_grTexDownloadTablePartial@20", "grTexDownloadTablePartial", 0 },
    { "_GRTEXNCCTABLE@8", "_grTexNCCTable@8", "grTexNCCTable", 0 },
    { "_GRTEXSOURCE@16", "_grTexSource@16", "grTexSource", 1 },
    { "_GRTEXCOMBINE@28", "_grTexCombine@28", "grTexCombine", 1 },
    { "_GRTEXFILTERMODE@12", "_grTexFilterMode@12", "grTexFilterMode", 1 },
    { "_GRTEXCLAMPMODE@12", "_grTexClampMode@12", "grTexClampMode", 1 },
    { "_GRTEXMIPMAPMODE@12", "_grTexMipMapMode@12", "grTexMipMapMode", 1 },
    { "_GRTEXLODBIASVALUE@8", "_grTexLodBiasValue@8", "grTexLodBiasValue", 1 },
    { "_GRTEXDETAILCONTROL@16", "_grTexDetailControl@16", "grTexDetailControl", 0 },
    { "_GRTEXMULTIBASE@8", "_grTexMultibase@8", "grTexMultibase", 0 },
    { "_GRTEXMULTIBASEADDRESS@20", "_grTexMultibaseAddress@20", "grTexMultibaseAddress", 0 },
    { "_GRLFBLOCK@24", "_grLfbLock@24", "grLfbLock", 1 },
    { "_GRLFBUNLOCK@8", "_grLfbUnlock@8", "grLfbUnlock", 1 },
    { "_GRLFBREADREGION@28", "_grLfbReadRegion@28", "grLfbReadRegion", 1 },
    { "_GRLFBWRITEREGION@32", "_grLfbWriteRegion@32", "grLfbWriteRegion", 1 },
    { "_GRLFBCONSTANTALPHA@4", "_grLfbConstantAlpha@4", "grLfbConstantAlpha", 0 },
    { "_GRLFBCONSTANTDEPTH@4", "_grLfbConstantDepth@4", "grLfbConstantDepth", 0 },
    { "_GRLFBWRITECOLORFORMAT@4", "_grLfbWriteColorFormat@4", "grLfbWriteColorFormat", 0 },
    { "_GRLFBWRITECOLORSWIZZLE@8", "_grLfbWriteColorSwizzle@8", "grLfbWriteColorSwizzle", 0 },
    { "_GUCOLORCOMBINEFUNCTION@4", "_guColorCombineFunction@4", "guColorCombineFunction", 0 },
    { "_GUALPHASOURCE@4", "_guAlphaSource@4", "guAlphaSource", 0 },
    { "_GUFOGGENERATEEXP@8", "_guFogGenerateExp@8", "guFogGenerateExp", 0 },
    { "_GUFOGGENERATEEXP2@8", "_guFogGenerateExp2@8", "guFogGenerateExp2", 0 },
    { "_GUFOGGENERATELINEAR@12", "_guFogGenerateLinear@12", "guFogGenerateLinear", 0 },
    { "_GUFOGTABLEINDEXTOW@4", "_guFogTableIndexToW@4", "guFogTableIndexToW", 0 },
    { "_GUTEXMEMRESET@0", "_guTexMemReset@0", "guTexMemReset", 0 },
    { "_GUTEXMEMQUERYAVAIL@4", "_guTexMemQueryAvail@4", "guTexMemQueryAvail", 0 },
    { "_GUTEXALLOCATEMEMORY@60", "_guTexAllocateMemory@60", "guTexAllocateMemory", 0 },
    { "_GUTEXDOWNLOADMIPMAP@12", "_guTexDownloadMipMap@12", "guTexDownloadMipMap", 0 },
    { "_GUTEXSOURCE@4", "_guTexSource@4", "guTexSource", 0 },
    { "_GUTEXCOMBINEFUNCTION@8", "_guTexCombineFunction@8", "guTexCombineFunction", 0 },
    { "_GUTEXGETCURRENTMIPMAP@4", "_guTexGetCurrentMipMap@4", "guTexGetCurrentMipMap", 0 },
    { "_GUTEXGETMIPMAPINFO@4", "_guTexGetMipMapInfo@4", "guTexGetMipMapInfo", 0 }
  };
  int total = (int)(sizeof(kSyms2) / sizeof(kSyms2[0]));
  int present = 0, req_missing = 0, i;
  for (i = 0; i < total; ++i) {
    if (gtool_probe_symbol(kSyms2[i].u, kSyms2[i].m, kSyms2[i].p)) {
      present++;
    } else if (kSyms2[i].req) {
      req_missing++;
    }
  }
  conf_sig_mix_u32(ctx, (uint32_t)present);
  conf_set_detail(ctx, "%d/%d Glide 2.x canonical exports present (req_missing=%d)",
                  present, total, req_missing);
  if (req_missing > 0) return CONF_FAIL;
  return (present == total) ? CONF_PASS : CONF_WARN;
#else
  typedef struct { const char* m; const char* p; int req; } Sym3Spec;
  static const Sym3Spec kCore3[] = {
    { "_grGlideInit@0", "grGlideInit", 1 },
    { "_grGlideShutdown@0", "grGlideShutdown", 1 },
    { "_grGetString@4", "grGetString", 1 },
    { "_grGet@12", "grGet", 1 },
    { "_grReset@4", "grReset", 1 },
    { "_grQueryResolutions@8", "grQueryResolutions", 1 },
    { "_grGetProcAddress@4", "grGetProcAddress", 1 },
    { "_grSstSelect@4", "grSstSelect", 1 },
    { "_grSstWinOpen@28", "grSstWinOpen", 1 },
    { "_grSstWinClose@4", "grSstWinClose", 1 },
    { "_grSstOrigin@4", "grSstOrigin", 1 },
    { "_grBufferClear@12", "grBufferClear", 1 },
    { "_grBufferSwap@4", "grBufferSwap", 1 },
    { "_grRenderBuffer@4", "grRenderBuffer", 1 },
    { "_grFinish@0", "grFinish", 1 },
    { "_grFlush@0", "grFlush", 1 },
    { "_grClipWindow@16", "grClipWindow", 1 },
    { "_grCoordinateSpace@4", "grCoordinateSpace", 1 },
    { "_grViewport@16", "grViewport", 1 },
    { "_grDepthRange@8", "grDepthRange", 1 },
    { "_grCullMode@4", "grCullMode", 1 },
    { "_grDitherMode@4", "grDitherMode", 1 },
    { "_grColorMask@8", "grColorMask", 1 },
    { "_grDepthBufferMode@4", "grDepthBufferMode", 1 },
    { "_grDepthBufferFunction@4", "grDepthBufferFunction", 1 },
    { "_grDepthMask@4", "grDepthMask", 1 },
    { "_grDepthBiasLevel@4", "grDepthBiasLevel", 1 },
    { "_grColorCombine@20", "grColorCombine", 1 },
    { "_grAlphaCombine@20", "grAlphaCombine", 1 },
    { "_grAlphaBlendFunction@16", "grAlphaBlendFunction", 1 },
    { "_grAlphaTestFunction@4", "grAlphaTestFunction", 1 },
    { "_grAlphaTestReferenceValue@4", "grAlphaTestReferenceValue", 1 },
    { "_grConstantColorValue@4", "grConstantColorValue", 1 },
    { "_grChromakeyMode@4", "grChromakeyMode", 1 },
    { "_grChromakeyValue@4", "grChromakeyValue", 1 },
    { "_grFogMode@4", "grFogMode", 1 },
    { "_grFogColorValue@4", "grFogColorValue", 1 },
    { "_grFogTable@4", "grFogTable", 1 },
    { "_grVertexLayout@12", "grVertexLayout", 1 },
    { "_grDrawPoint@4", "grDrawPoint", 1 },
    { "_grDrawLine@8", "grDrawLine", 1 },
    { "_grDrawTriangle@12", "grDrawTriangle", 1 },
    { "_grDrawVertexArray@12", "grDrawVertexArray", 1 },
    { "_grDrawVertexArrayContiguous@16", "grDrawVertexArrayContiguous", 1 },
    { "_grStippleMode@4", "grStippleMode", 0 },
    { "_grStipplePattern@4", "grStipplePattern", 0 },
    { "_grEnable@4", "grEnable", 1 },
    { "_grDisable@4", "grDisable", 1 },
    { "_grDisableAllEffects@0", "grDisableAllEffects", 1 },
    { "_grLoadGammaTable@16", "grLoadGammaTable", 1 },
    { "_grGlideGetState@4", "grGlideGetState", 1 },
    { "_grGlideSetState@4", "grGlideSetState", 1 },
    { "_grLfbLock@24", "grLfbLock", 1 },
    { "_grLfbUnlock@8", "grLfbUnlock", 1 },
    { "_grLfbReadRegion@28", "grLfbReadRegion", 1 },
    { "_grLfbWriteRegion@36", "grLfbWriteRegion", 1 },
    { "_grTexMinAddress@4", "grTexMinAddress", 1 },
    { "_grTexMaxAddress@4", "grTexMaxAddress", 1 },
    { "_grTexCalcMemRequired@16", "grTexCalcMemRequired", 1 },
    { "_grTexDownloadMipMap@16", "grTexDownloadMipMap", 1 },
    { "_grTexDownloadTable@8", "grTexDownloadTable", 1 },
    { "_grTexSource@16", "grTexSource", 1 },
    { "_grTexCombine@28", "grTexCombine", 1 },
    { "_grTexFilterMode@12", "grTexFilterMode", 1 },
    { "_grTexClampMode@12", "grTexClampMode", 1 },
    { "_grTexMipMapMode@12", "grTexMipMapMode", 1 },
    { "_grTexLodBiasValue@8", "grTexLodBiasValue", 1 },
    { "_grTexNCCTable@4", "grTexNCCTable", 1 },
    { "_guFogGenerateLinear@12", "guFogGenerateLinear", 0 },
    { "_guFogGenerateExp2@8", "guFogGenerateExp2", 0 }
  };
  static const char* const kExt3Procs[] = {
    "grColorCombineExt", "grAlphaCombineExt",
    "grTexColorCombineExt", "grTexAlphaCombineExt",
    "grConstantColorValueExt", "grAlphaBlendFunctionExt",
    "grChromaRangeModeExt", "grChromaRangeExt",
    "grTexChromaModeExt", "grTexChromaRangeExt",
    "grColorMaskExt", "grBufferClearExt",
    "grStencilFuncExt", "grStencilMaskExt", "grStencilOpExt",
    "grLfbConstantStencilExt", "grTextureBufferExt", "grGetGammaTableExt"
  };
  int core_tot = (int)(sizeof(kCore3) / sizeof(kCore3[0]));
  int core_ok = 0, req_missing = 0, ext_ok = 0, i;
  int ext_tot = (int)(sizeof(kExt3Procs) / sizeof(kExt3Procs[0]));
  for (i = 0; i < core_tot; ++i) {
    if (gtool_probe_symbol(NULL, kCore3[i].m, kCore3[i].p)) {
      core_ok++;
    } else if (kCore3[i].req) {
      req_missing++;
    }
  }
  for (i = 0; i < ext_tot; ++i) {
    if (gtool_try_get_proc_address(kExt3Procs[i]) > 0) {
      ext_ok++;
    }
  }
  conf_sig_mix_u32(ctx, (uint32_t)(core_ok | (ext_ok << 8)));
  conf_set_detail(ctx, "core=%d/%d (req_missing=%d) VSA100_procs=%d/%d",
                  core_ok, core_tot, req_missing, ext_ok, ext_tot);
  if (req_missing > 0) return CONF_FAIL;
  return (core_ok == core_tot) ? CONF_PASS : CONF_WARN;
#endif
}

/* 1. Version & identity strings */
static ConfStatus test_abi_version_string(ConfContext* ctx) {
  if (ctx->caps.version_str[0] == '\0') {
    conf_set_detail(ctx, "version string is empty");
    return CONF_FAIL;
  }
#if defined(_WIN32)
  /* Authentic 3dfx Win32 DLLs embed a 040904E4 (US English / CP1252)
   * VS_VERSION_INFO StringFileInfo block with FileVersion and
   * "Graphics Subsystem" (queried directly by games such as Total
   * Annihilation: Kingdoms' ChooseRenderer.exe). */
  {
    typedef DWORD (WINAPI *PFN_GetFileVersionInfoSizeA)(LPCSTR, LPDWORD);
    typedef BOOL  (WINAPI *PFN_GetFileVersionInfoA)(LPCSTR, DWORD, DWORD, LPVOID);
    typedef BOOL  (WINAPI *PFN_VerQueryValueA)(LPCVOID, LPCSTR, LPVOID*, PUINT);
    HMODULE hGlide = GetModuleHandleA(
#if GLIDE_VERSION == 3
        "glide3x.dll"
#else
        "glide2x.dll"
#endif
    );
    HMODULE hVer = LoadLibraryA("version.dll");
    if (hGlide && hVer) {
      PFN_GetFileVersionInfoSizeA pSize =
          (PFN_GetFileVersionInfoSizeA)GetProcAddress(hVer, "GetFileVersionInfoSizeA");
      PFN_GetFileVersionInfoA pInfo =
          (PFN_GetFileVersionInfoA)GetProcAddress(hVer, "GetFileVersionInfoA");
      PFN_VerQueryValueA pQuery =
          (PFN_VerQueryValueA)GetProcAddress(hVer, "VerQueryValueA");
      char modPath[MAX_PATH];
      if (pSize && pInfo && pQuery &&
          GetModuleFileNameA(hGlide, modPath, MAX_PATH) > 0) {
        DWORD dummy = 0;
        DWORD sz = pSize(modPath, &dummy);
        void* buf = sz ? malloc((size_t)sz) : NULL;
        LPVOID fvPtr = NULL, gsPtr = NULL;
        UINT fvLen = 0, gsLen = 0;
        int ok = 0;
        if (buf && pInfo(modPath, 0, sz, buf) &&
            pQuery(buf, "\\StringFileInfo\\040904E4\\FileVersion", &fvPtr, &fvLen) &&
            fvPtr && fvLen > 0 &&
            pQuery(buf, "\\StringFileInfo\\040904E4\\Graphics Subsystem", &gsPtr, &gsLen) &&
            gsPtr && gsLen > 0) {
          ok = 1;
        }
        free(buf);
        FreeLibrary(hVer);
        if (!ok) {
          conf_set_detail(ctx, "missing Win32 VS_VERSION_INFO 040904E4 FileVersion or Graphics Subsystem");
          return CONF_FAIL;
        }
      } else {
        FreeLibrary(hVer);
      }
    } else if (hVer) {
      FreeLibrary(hVer);
    }
  }
#endif
  conf_set_detail(ctx, "ver='%s' hw='%s' renderer='%s'",
                  ctx->caps.version_str,
                  ctx->caps.hardware_str[0] ? ctx->caps.hardware_str : "-",
                  ctx->caps.renderer_str[0] ? ctx->caps.renderer_str : "-");
  return CONF_PASS;
}

/* 2. Hardware query invariants */
static ConfStatus test_abi_hw_query_invariants(ConfContext* ctx) {
  if (ctx->caps.num_boards < 1) {
    conf_set_detail(ctx, "num_boards=%d (< 1)", ctx->caps.num_boards);
    return CONF_FAIL;
  }
  if (ctx->caps.num_tmu < 1 || ctx->caps.num_tmu > 4) {
    conf_set_detail(ctx, "num_tmu=%d (expected 1..4)", ctx->caps.num_tmu);
    return CONF_FAIL;
  }
  if (ctx->caps.fb_ram_kb < 1024 || ctx->caps.tmu_ram_kb < 1024) {
    conf_set_detail(ctx, "fb_ram=%d KB, tmu_ram=%d KB (expected >= 1024 KB)",
                    ctx->caps.fb_ram_kb, ctx->caps.tmu_ram_kb);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "boards=%d tmus=%d fb=%dKB tmu=%dKB maxTex=%d",
                  ctx->caps.num_boards, ctx->caps.num_tmu,
                  ctx->caps.fb_ram_kb, ctx->caps.tmu_ram_kb,
                  ctx->caps.max_tex_size);
  return CONF_PASS;
}

/* 3. Screen dimensions after grSstWinOpen(640x480) */
static ConfStatus test_abi_screen_dimensions(ConfContext* ctx) {
#if GLIDE_VERSION == 3
  FxI32 vp[4] = {0, 0, 0, 0};
  if (grGet(GR_VIEWPORT, sizeof(vp), vp) == 0) {
    conf_set_detail(ctx, "grGet(GR_VIEWPORT) returned 0");
    return CONF_FAIL;
  }
  if (vp[2] != 640 || vp[3] != 480) {
    conf_set_detail(ctx, "GR_VIEWPORT=%dx%d (expected 640x480)", (int)vp[2], (int)vp[3]);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_VIEWPORT=(%d,%d,%d,%d)", (int)vp[0], (int)vp[1], (int)vp[2], (int)vp[3]);
  return CONF_PASS;
#else
  FxU32 w = grSstScreenWidth();
  FxU32 h = grSstScreenHeight();
  if (w != 640u || h != 480u) {
    conf_set_detail(ctx, "grSstScreenWidth/Height=%lux%lu (expected 640x480)",
                    (unsigned long)w, (unsigned long)h);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "%lux%lu", (unsigned long)w, (unsigned long)h);
  return CONF_PASS;
#endif
}

/* 4. TMU texture address bounds & alignment
 * Authentic 3dfx ditex.c (sst1/cvg: total_mem - 8; h3/h5: total_mem - 16):
 * grTexMaxAddress returns the last valid aligned texture start address,
 * strictly less than total_mem and never an exact 2 MB multiple (Slave Zero's
 * 3dfx.dll computes num_banks = (int)((max - min) / 2MB + 1) and spins
 * forever on a 0-byte trailing bank if (max - min) % 2MB == 0).
 */
static ConfStatus test_abi_tex_address_range(ConfContext* ctx) {
  FxU32 min0 = grTexMinAddress(GR_TMU0);
  FxU32 max0 = grTexMaxAddress(GR_TMU0);
  FxU32 align = 8u;
#if GLIDE_VERSION == 3
  FxI32 q_align = 0, q_mem = 0;
  if (grGet(GR_TEXTURE_ALIGN, 4, &q_align) == 4 && q_align > 0) {
    align = (FxU32)q_align;
  }
  grGet(GR_MEMORY_TMU, 4, &q_mem);
#endif
  if (max0 <= min0) {
    conf_set_detail(ctx, "TMU0 invalid range: min=0x%lx max=0x%lx",
                    (unsigned long)min0, (unsigned long)max0);
    return CONF_FAIL;
  }
  if ((min0 & 7u) != 0u) {
    conf_set_detail(ctx, "TMU0 minAddress=0x%lx not 8-byte aligned", (unsigned long)min0);
    return CONF_FAIL;
  }
  if ((max0 % align) != 0u) {
    conf_set_detail(ctx, "TMU0 maxAddress=0x%lx not %lu-byte aligned",
                    (unsigned long)max0, (unsigned long)align);
    return CONF_FAIL;
  }
  if (((max0 - min0) & 0x1FFFFFu) == 0u) {
    conf_set_detail(ctx,
                    "TMU0 maxAddress=0x%lx is exact 2MB multiple (expected total_mem - %lu)",
                    (unsigned long)max0, (unsigned long)align);
    return CONF_FAIL;
  }
#if GLIDE_VERSION == 3
  if (q_mem > 0 && max0 >= (FxU32)q_mem) {
    conf_set_detail(ctx,
                    "TMU0 maxAddress=0x%lx >= GR_MEMORY_TMU=0x%lx (expected total_mem - %lu)",
                    (unsigned long)max0, (unsigned long)q_mem, (unsigned long)align);
    return CONF_FAIL;
  }
#endif
  if (ctx->caps.num_tmu >= 2) {
    FxU32 min1 = grTexMinAddress(GR_TMU1);
    FxU32 max1 = grTexMaxAddress(GR_TMU1);
    if (max1 <= min1) {
      conf_set_detail(ctx, "TMU1 invalid range: min=0x%lx max=0x%lx",
                      (unsigned long)min1, (unsigned long)max1);
      return CONF_FAIL;
    }
    if ((max1 % align) != 0u || ((max1 - min1) & 0x1FFFFFu) == 0u) {
      conf_set_detail(ctx,
                      "TMU1 maxAddress=0x%lx invalid (must be %lu-byte aligned and not exact 2MB multiple)",
                      (unsigned long)max1, (unsigned long)align);
      return CONF_FAIL;
    }
    conf_set_detail(ctx, "TMU0=[0x%lx..0x%lx] TMU1=[0x%lx..0x%lx] (align=%lu)",
                    (unsigned long)min0, (unsigned long)max0,
                    (unsigned long)min1, (unsigned long)max1,
                    (unsigned long)align);
  } else {
    conf_set_detail(ctx, "TMU0=[0x%lx..0x%lx] (1 TMU, align=%lu)",
                    (unsigned long)min0, (unsigned long)max0,
                    (unsigned long)align);
  }
  return CONF_PASS;
}

/* 5. grTexCalcMemRequired exact byte sizing & 8-byte alignment
 * Cross-checked against 3dfx CVG ditex.c (_grTexTextureMemRequired):
 *   - 16x16 1x1 RGB565 single LOD = 512 bytes
 *   - 16x16 1x1 RGB332 single LOD = 256 bytes
 *   - 16x8  2x1 RGB565 single LOD = 256 bytes
 *   - 256->1 1x1 RGB565 full mip  = (87381 * 2 + 7) & ~7 = 174768 bytes
 *   - 1x1   1x1 RGB332 single LOD = (1 + 7) & ~7 = 8 bytes (8-byte alignment!)
 */
static ConfStatus test_abi_tex_calc_mem_required(ConfContext* ctx) {
  FxU32 s_16_565   = grTexCalcMemRequired(CONF_LOD_16,  CONF_LOD_16,  CONF_ASPECT_1x1, GR_TEXFMT_RGB_565);
  FxU32 s_16_332   = grTexCalcMemRequired(CONF_LOD_16,  CONF_LOD_16,  CONF_ASPECT_1x1, GR_TEXFMT_RGB_332);
  FxU32 s_16_2x1   = grTexCalcMemRequired(CONF_LOD_16,  CONF_LOD_16,  CONF_ASPECT_2x1, GR_TEXFMT_RGB_565);
  FxU32 s_256_mip  = grTexCalcMemRequired(CONF_LOD_1,   CONF_LOD_256, CONF_ASPECT_1x1, GR_TEXFMT_RGB_565);
  FxU32 s_1_332    = grTexCalcMemRequired(CONF_LOD_1,   CONF_LOD_1,   CONF_ASPECT_1x1, GR_TEXFMT_RGB_332);
  int warns = 0;

  conf_sig_mix_u32(ctx, s_16_565);
  conf_sig_mix_u32(ctx, s_16_332);
  conf_sig_mix_u32(ctx, s_16_2x1);
  conf_sig_mix_u32(ctx, s_256_mip);
  conf_sig_mix_u32(ctx, s_1_332);

  if (s_16_565 != 512u || s_16_332 != 256u || s_16_2x1 != 256u) {
    conf_set_detail(ctx, "single-LOD mismatch: 16x16_565=%lu(512) 16x16_332=%lu(256) 16_2x1_565=%lu(256)",
                    (unsigned long)s_16_565, (unsigned long)s_16_332, (unsigned long)s_16_2x1);
    return CONF_FAIL;
  }
  /* Allow 174768 (8-byte rounded) or 174762 (unrounded) with WARN if unrounded */
  if (s_256_mip != 174768u) {
    if (s_256_mip == 174762u) {
      warns++;
    } else {
      conf_set_detail(ctx, "256->1 RGB565 mip=%lu (expected 174768)", (unsigned long)s_256_mip);
      return CONF_FAIL;
    }
  }
  /* SST-1/CVG use 8-byte texture alignment (1x1 RGB332 -> 8);
   * H3/Voodoo3/VSA-100 use 16-byte texture alignment (1x1 RGB332 -> 16). */
  if (s_1_332 != 8u && s_1_332 != 16u) {
    if (s_1_332 == 1u) {
      warns++;
    } else {
      conf_set_detail(ctx, "1x1 RGB332=%lu (expected 8 or 16)", (unsigned long)s_1_332);
      return CONF_FAIL;
    }
  }
  if (warns > 0) {
    conf_set_detail(ctx, "missing 8-byte alignment rounding: 256_mip=%lu(174768) 1x1_332=%lu(8)",
                    (unsigned long)s_256_mip, (unsigned long)s_1_332);
    return ctx->strict ? CONF_FAIL : CONF_WARN;
  }
  conf_set_detail(ctx, "16_565=512 16_332=256 16_2x1=256 256_mip=174768 1x1_332=8");
  return CONF_PASS;
}

/* 6. guFogTableIndexToW & guFogGenerateExp (3dfx gu.c formula)
 * Cross-checked across SST1, CVG, and H5 gu.c:
 *   guFogTableIndexToW(i) = pow(2.0, 3.0 + (i >> 2)) / (8 - (i & 3))
 *   i=0 -> 1.0, i=4 -> 2.0, i=8 -> 4.0, i=63 -> 52428.8
 */
static ConfStatus test_abi_fog_table_math(ConfContext* ctx) {
  GrFog_t ft[CONF_FOG_TABLE_SIZE];
  int i;
  int monotonic = 1;
  float w0, w4, w63;
  float exp_w63 = 262144.0f / 5.0f; /* 52428.8 */

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(guFogTableIndexToW) || !G2_HAS_OPTIONAL_FUNC(guFogGenerateExp)) {
    conf_set_detail(ctx, "guFogTableIndexToW/guFogGenerateExp not exported");
    return CONF_SKIP;
  }
#endif

  w0  = guFogTableIndexToW(0);
  w4  = guFogTableIndexToW(4);
  w63 = guFogTableIndexToW(63);
  if (fabs((double)w0 - 1.0) > 0.01 || fabs((double)w4 - 2.0) > 0.01 || fabs((double)w63 - (double)exp_w63) > 10.0) {
    conf_set_detail(ctx, "IndexToW mismatch: w0=%.2f(1.0) w4=%.2f(2.0) w63=%.1f(%.1f)",
                    (double)w0, (double)w4, (double)w63, (double)exp_w63);
    return CONF_FAIL;
  }

  memset(ft, 0, sizeof(ft));
  guFogGenerateExp(ft, 0.01f);
  for (i = 1; i < CONF_FOG_TABLE_SIZE; ++i) {
    if (ft[i] < ft[i - 1]) {
      monotonic = 0;
      break;
    }
  }
  if (!monotonic || ft[CONF_FOG_TABLE_SIZE - 1] < 250) {
    conf_set_detail(ctx, "guFogGenerateExp non-monotonic or low far fog (ft[0]=%u ft[63]=%u)",
                    (unsigned)ft[0], (unsigned)ft[CONF_FOG_TABLE_SIZE - 1]);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "w0=%.1f w4=%.1f w63=%.1f exp[0]=%u exp[63]=%u",
                  (double)w0, (double)w4, (double)w63,
                  (unsigned)ft[0], (unsigned)ft[CONF_FOG_TABLE_SIZE - 1]);
  return CONF_PASS;
}

/* 7. Optional exports / Glide 3.x extensions inventory */
static ConfStatus test_abi_optional_exports(ConfContext* ctx) {
#if GLIDE_VERSION == 3
  conf_set_detail(ctx, "TEXFMT=%d COMBINE=%d PIXEXT=%d TEXBUF=%d TEXUMA=%d GETGAMMA=%d",
                  ctx->caps.has_ext_texfmt, ctx->caps.has_ext_combine,
                  ctx->caps.has_ext_pixext, ctx->caps.has_ext_texbuf,
                  ctx->caps.has_ext_texuma, ctx->caps.has_ext_getgamma);
  return CONF_PASS;
#else
  int have = 0;
  int total = 0;
  total++; if (G2_HAS_OPTIONAL_FUNC(grGlideGetState)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grGlideSetState)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grTexDownloadMipMapLevel)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grTexDownloadMipMapLevelPartial)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grDrawPoint)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grDrawLine)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grSstOrigin)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grLfbConstantAlpha)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grLfbConstantDepth)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grLfbWriteColorFormat)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(guFogTableIndexToW)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(guFogGenerateLinear)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grSstStatus)) have++;
  conf_set_detail(ctx, "%d/%d extended Glide 2.x exports present", have, total);
  return (have == total) ? CONF_PASS : CONF_WARN;
#endif
}

/* 8. grSstWinClose -> grSstWinOpen reopen lifecycle + clean render */
static ConfStatus test_state_win_reopen(ConfContext* ctx) {
  uint16_t px = 0;

  conf_close_window(ctx);
  if (!conf_open_window(ctx, GR_ORIGIN_UPPER_LEFT)) {
    conf_set_detail(ctx, "grSstWinOpen failed on reopen");
    return CONF_FAIL;
  }
  grBufferClear(0x00102030u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF00u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 0, 255, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px)) {
    conf_set_detail(ctx, "readback failed after reopen");
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px, 0, 255, 0, 8)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px, &r, &g, &b);
    conf_set_detail(ctx, "post-reopen pixel=(%u,%u,%u) expected=(0,255,0)", r, g, b);
    return CONF_FAIL;
  }
#if GLIDE_VERSION == 3
  /* Authentic 3dfx Glide 3.x (h3/glide3/src/gsst.c) preserves grVertexLayout
   * across grSstWinClose -> grSstWinOpen. Verify a compact 32-byte layout
   * survives reopen without re-calling grVertexLayout. */
  {
    typedef struct {
      float x, y, z, q;
      FxU32 pargb;
      float s, t;
      FxU32 pad;
    } CompactV32;
    CompactV32 cv[3] = {
      { 100.0f, 100.0f, 0.0f, 1.0f, 0xFF00FF00u, 0.0f, 0.0f, 0u },
      { 260.0f, 100.0f, 0.0f, 1.0f, 0xFF00FF00u, 1.0f, 0.0f, 0u },
      { 180.0f, 260.0f, 0.0f, 1.0f, 0xFF00FF00u, 0.5f, 1.0f, 0u }
    };
    FxU32 hwnd = 0;
#if defined(_WIN32)
    hwnd = conf_ensure_win32_hwnd(640, 480);
#endif
    grReset(GR_VERTEX_PARAMETER);
    grVertexLayout(GR_PARAM_XY,    offsetof(CompactV32, x),     GR_PARAM_ENABLE);
    grVertexLayout(GR_PARAM_Z,     offsetof(CompactV32, z),     GR_PARAM_ENABLE);
    grVertexLayout(GR_PARAM_Q,     offsetof(CompactV32, q),     GR_PARAM_ENABLE);
    grVertexLayout(GR_PARAM_PARGB, offsetof(CompactV32, pargb), GR_PARAM_ENABLE);
    grVertexLayout(GR_PARAM_ST0,   offsetof(CompactV32, s),     GR_PARAM_ENABLE);

    conf_close_window(ctx);
    ctx->caps.ctx = grSstWinOpen(
        hwnd, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
        GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1);
    if (!ctx->caps.ctx) {
      conf_set_detail(ctx, "grSstWinOpen failed on vertex-layout reopen");
      return CONF_FAIL;
    }
    ctx->caps.is_open = 1;
    ctx->caps.screen_w = 640;
    ctx->caps.screen_h = 480;
    grDisableAllEffects();
    grRenderBuffer(GR_BUFFER_BACKBUFFER);
    grClipWindow(0, 0, 640, 480);
    grCullMode(GR_CULL_DISABLE);
    grColorMask(FXTRUE, FXFALSE);
    grDepthMask(FXFALSE);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
    grConstantColorValue(0xFF00FF00u);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDrawVertexArrayContiguous(GR_TRIANGLES, 3, cv, (FxU32)sizeof(CompactV32));
    conf_finish();
    px = 0;
    if (!conf_read_backbuffer_pixel(ctx, 180, 150, &px) ||
        !conf_rgb565_near(px, 0, 255, 0, 8)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px, &r, &g, &b);
      conf_setup_vertex_layout();
      conf_set_detail(ctx, "grVertexLayout lost across grSstWinOpen (px=%u,%u,%u)", r, g, b);
      return CONF_FAIL;
    }
    conf_setup_vertex_layout();
  }
#endif
  conf_set_detail(ctx, "reopen + draw verified (0,255,0)");
  return CONF_PASS;
}

/* 9. grGlideGetState / grGlideSetState rendering round-trip */
static ConfStatus test_state_get_set_roundtrip(ConfContext* ctx) {
  uint16_t px = 0;
  uint8_t r, g, b;

#if GLIDE_VERSION == 3
  FxI32 state_sz = 0;
  void* state_buf = NULL;
  if (grGet(GR_GLIDE_STATE_SIZE, sizeof(state_sz), &state_sz) == 0 || state_sz <= 0 || state_sz > 65536) {
    conf_set_detail(ctx, "grGet(GR_GLIDE_STATE_SIZE) returned invalid size %ld", (long)state_sz);
    return CONF_FAIL;
  }
  state_buf = malloc((size_t)state_sz);
  if (!state_buf) {
    conf_set_detail(ctx, "malloc(%ld) failed", (long)state_sz);
    return CONF_FAIL;
  }
#else
  GrState saved_state;
  if (!G2_HAS_OPTIONAL_FUNC(grGlideGetState) || !G2_HAS_OPTIONAL_FUNC(grGlideSetState)) {
    conf_set_detail(ctx, "grGlideGetState/SetState not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  /* Set known "saved" state: constant RED, full clip, no cull */
  grConstantColorValue(0xFFFF0000u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grClipWindow(0, 0, 640, 480);

#if GLIDE_VERSION == 3
  grGlideGetState(state_buf);
#else
  grGlideGetState(&saved_state);
#endif

  /* Mutate state heavily: constant BLUE, tiny clip excluding (150,150), inverted combine */
  grConstantColorValue(0xFF0000FFu);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXTRUE);
  grClipWindow(0, 0, 32, 32);

  /* Restore saved state */
#if GLIDE_VERSION == 3
  grGlideSetState(state_buf);
  free(state_buf);
#else
  grGlideSetState(&saved_state);
#endif

  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 0, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  conf_unpack_rgb565(px, &r, &g, &b);
  if (!conf_rgb565_near(px, 255, 0, 0, 8)) {
    conf_set_detail(ctx, "after grGlideSetState got (%u,%u,%u) expected RED (255,0,0)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "state round-trip restored constant color, combine, and clip");
  return CONF_PASS;
}

/* 10. grDisableAllEffects disables blend, alpha-test, chromakey, depth, fog */
static ConfStatus test_state_disable_all_effects(ConfContext* ctx) {
  uint16_t px = 0;
  uint8_t r, g, b;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue background */

  /* Enable hostile effects that would block or alter a red quad */
  grAlphaTestFunction(GR_CMP_NEVER);
  grAlphaBlendFunction(GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE);
  grChromakeyValue(0xFFFF0000u);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_NEVER);
  grFogColorValue(0x0000FF00u);
  grFogMode(CONF_FOG_WITH_ITER_ALPHA);

  /* Now disable all effects in one call */
  grDisableAllEffects();

  grConstantColorValue(0xFFFF0000u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 255, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  conf_unpack_rgb565(px, &r, &g, &b);
  if (!conf_rgb565_near(px, 255, 0, 0, 8)) {
    conf_set_detail(ctx, "effect leaked after grDisableAllEffects: got (%u,%u,%u) expected (255,0,0)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "blend/alpha-test/chromakey/depth/fog all cleared");
  return CONF_PASS;
}

/* 10b. grBufferSwap(0) front-buffer promotion & Glide 2.x Tri/Perf stats */
static ConfStatus test_state_swap_and_stats(ConfContext* ctx) {
  uint16_t px_front = 0, px_back = 0;
  int front_ok = 0;
#if GLIDE_VERSION == 2
  typedef void (FX_CALL *pfn_Void)(void);
  typedef void (FX_CALL *pfn_TriStats)(FxU32*, FxU32*);
  typedef void (FX_CALL *pfn_PerfStats)(GrSstPerfStats_t*);
  pfn_Void fn_reset_tri = NULL;
  pfn_Void fn_reset_perf = NULL;
  pfn_TriStats fn_tri_stats = NULL;
  pfn_PerfStats fn_perf_stats = NULL;
  FxU32 tris = 0, nans = 0;
  GrSstPerfStats_t perf;

#if defined(_WIN32)
  {
    HMODULE mod = GetModuleHandleA("glide2x.dll");
    if (mod) {
      FARPROC p1 = GetProcAddress(mod, "_grResetTriStats@0");
      FARPROC p2 = GetProcAddress(mod, "_grSstResetPerfStats@0");
      FARPROC p3 = GetProcAddress(mod, "_grTriStats@8");
      FARPROC p4 = GetProcAddress(mod, "_grSstPerfStats@4");
      if (!p1) p1 = GetProcAddress(mod, "grResetTriStats");
      if (!p2) p2 = GetProcAddress(mod, "grSstResetPerfStats");
      if (!p3) p3 = GetProcAddress(mod, "grTriStats");
      if (!p4) p4 = GetProcAddress(mod, "grSstPerfStats");
      if (p1) memcpy(&fn_reset_tri,  &p1, sizeof(fn_reset_tri));
      if (p2) memcpy(&fn_reset_perf, &p2, sizeof(fn_reset_perf));
      if (p3) memcpy(&fn_tri_stats,  &p3, sizeof(fn_tri_stats));
      if (p4) memcpy(&fn_perf_stats, &p4, sizeof(fn_perf_stats));
    }
  }
#elif !defined(__DOS__) && !defined(__MSDOS__)
  {
    void* p1 = dlsym(RTLD_DEFAULT, "grResetTriStats");
    void* p2 = dlsym(RTLD_DEFAULT, "grSstResetPerfStats");
    void* p3 = dlsym(RTLD_DEFAULT, "grTriStats");
    void* p4 = dlsym(RTLD_DEFAULT, "grSstPerfStats");
    if (p1) memcpy(&fn_reset_tri,  &p1, sizeof(fn_reset_tri));
    if (p2) memcpy(&fn_reset_perf, &p2, sizeof(fn_reset_perf));
    if (p3) memcpy(&fn_tri_stats,  &p3, sizeof(fn_tri_stats));
    if (p4) memcpy(&fn_perf_stats, &p4, sizeof(fn_perf_stats));
  }
#endif
#endif

  conf_reset_render_state(ctx);
#if GLIDE_VERSION == 2
  if (fn_reset_tri)  fn_reset_tri();
  if (fn_reset_perf) fn_reset_perf();
#endif
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFF00FFu); /* Magenta */
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 255, 0, 255, 255);
  grBufferSwap(0);
  conf_finish();

  if (grLfbReadRegion(GR_BUFFER_FRONTBUFFER, 150, 150, 1, 1, 2, &px_front) &&
      conf_rgb565_near(px_front, 255, 0, 255, 16)) {
    front_ok = 1;
  }

  /* Verify backbuffer still renders cleanly after swap */
  grBufferClear(0x0000FF00u, 0, GR_WDEPTHVALUE_FARTHEST);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_back) ||
      !conf_rgb565_near(px_back, 0, 255, 0, 12)) {
    conf_set_detail(ctx, "post-swap backbuffer clear failed: 0x%04x", (unsigned)px_back);
    return CONF_FAIL;
  }

#if GLIDE_VERSION == 2
  memset(&perf, 0, sizeof(perf));
  if (fn_tri_stats)  fn_tri_stats(&tris, &nans);
  if (fn_perf_stats) fn_perf_stats(&perf);
  conf_set_detail(ctx, "grBufferSwap(0) front=%s(0x%04x) trisProc=%lu trisDrawn=%lu pixIn=%lu",
                  front_ok ? "OK" : "n/a", (unsigned)px_front,
                  (unsigned long)tris, (unsigned long)nans, (unsigned long)perf.pixelsIn);
#else
  conf_set_detail(ctx, "grBufferSwap(0) front=%s(0x%04x) post-swap back=OK",
                  front_ok ? "OK" : "n/a", (unsigned)px_front);
#endif
  return front_ok ? CONF_PASS : CONF_WARN;
}

/* 10c. Exhaustive grGlideGetState / grGlideSetState multi-stage round-trip */
static ConfStatus test_state_get_set_full_roundtrip(ConfContext* ctx) {
  static uint8_t saved_state[1024];
  GrFog_t ft[CONF_FOG_TABLE_SIZE];
  ConfVertex a, b, c;
  uint16_t px_key = 0, px_arej = 0, px_cull = 0, px_blend = 0;
  int i;

  conf_reset_render_state(ctx);
  for (i = 0; i < CONF_FOG_TABLE_SIZE; ++i) ft[i] = 128; /* 50% fog */
  grFogTable(ft);

  /* Program rich multi-stage state */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaTestFunction(GR_CMP_GREATER);
  grAlphaTestReferenceValue(128);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grFogColorValue(0x000000C8u); /* Blue fog (0,0,200) */
  grFogMode(CONF_FOG_WITH_TABLE);
  grChromakeyValue(0x00FF00FFu); /* Magenta key */
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  grCullMode(GR_CULL_NEGATIVE);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_ITERATED, FXFALSE);

  memset(saved_state, 0, sizeof(saved_state));
#if GLIDE_VERSION == 2
  grGlideGetState((GrState*)saved_state);
#else
  grGlideGetState(saved_state);
#endif

  /* Mutate every single stage */
  grDisableAllEffects();
  grCullMode(GR_CULL_POSITIVE);
  grConstantColorValue(0xFF00FF00u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* Clear Green background + depth (grBufferClear obeys grDepthMask), then restore */
  grDepthMask(FXTRUE);
  grBufferClear(0x0000C800u, 0, GR_WDEPTHVALUE_FARTHEST);
  grDepthMask(FXFALSE);
#if GLIDE_VERSION == 2
  grGlideSetState((GrState*)saved_state);
#else
  grGlideSetState(saved_state);
#endif

  /* 1. Chromakey Magenta (A=255) -> must punch through (stay Green 0,200,0) */
  conf_draw_quad(20, 20, 60, 60, 0, 1.0f / 16.0f, 255, 0, 255, 255);
  /* 2. Alpha=64 Red -> must fail alpha test >128 (stay Green) */
  conf_draw_quad(80, 20, 120, 60, 0, 1.0f / 16.0f, 200, 0, 0, 64);
  /* 3. CCW triangle (negative area in upper-left) -> must be culled (stay Green) */
  conf_set_vert(&a, 160, 20, 0, 1.0f / 16.0f, 200, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 140, 60, 0, 1.0f / 16.0f, 200, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c, 180, 60, 0, 1.0f / 16.0f, 200, 0, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);
  /* 4. Valid CW quad Red (200,0,0,A=192): 50% Blue fog -> (100,0,100),
   * blended 75% over Green (0,200,0) -> (75, 50, 75) */
  conf_draw_quad(200, 20, 240, 60, 0, 1.0f / 16.0f, 200, 0, 0, 192);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &px_key)  ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &px_arej) ||
      !conf_read_backbuffer_pixel(ctx, 160, 48, &px_cull) ||
      !conf_read_backbuffer_pixel(ctx, 220, 40, &px_blend)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_key,   0, 200,  0, 16) ||
      !conf_rgb565_near(px_arej,  0, 200,  0, 16) ||
      !conf_rgb565_near(px_cull,  0, 200,  0, 16) ||
      !conf_rgb565_near(px_blend, 75,  50, 75, 24)) {
    uint8_t rb, gb, bb;
    conf_unpack_rgb565(px_blend, &rb, &gb, &bb);
    conf_set_detail(ctx, "key=0x%04x(G) arej=0x%04x(G) cull=0x%04x(G) blend=(%u,%u,%u)[75,50,75]",
                    (unsigned)px_key, (unsigned)px_arej, (unsigned)px_cull, rb, gb, bb);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grGlideGetState/SetState restored depth/alpha/blend/fog/chromakey/cull");
  return CONF_PASS;
}

/* 10d. grRenderBuffer(GR_BUFFER_FRONTBUFFER) direct front-buffer clear & draw */
static ConfStatus test_state_render_buffer_front_draw(ConfContext* ctx) {
  uint16_t px_front = 0, px_back = 0;

  conf_reset_render_state(ctx);
  /* Clear backbuffer to Blue */
  grRenderBuffer(GR_BUFFER_BACKBUFFER);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Switch to FRONTBUFFER, clear to Black, draw Yellow quad */
  grRenderBuffer(GR_BUFFER_FRONTBUFFER);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFFFF00u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 255, 255, 0, 255);

  /* Restore BACKBUFFER before readback */
  grRenderBuffer(GR_BUFFER_BACKBUFFER);
  conf_finish();

  if (!grLfbReadRegion(GR_BUFFER_FRONTBUFFER, 150, 150, 1, 1, 2, &px_front) ||
      !conf_read_backbuffer_pixel(ctx, 150, 150, &px_back)) {
    conf_set_detail(ctx, "FRONTBUFFER readback unsupported");
    return CONF_WARN;
  }
  if (!conf_rgb565_near(px_front, 255, 255, 0, 16) ||
      !conf_rgb565_near(px_back,    0,   0, 255, 16)) {
    conf_set_detail(ctx, "front=0x%04x(Y) back=0x%04x(B)",
                    (unsigned)px_front, (unsigned)px_back);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grRenderBuffer(FRONTBUFFER) drew Yellow without disturbing Blue backbuffer");
  return CONF_PASS;
}

#if GLIDE_VERSION == 3
/* 11. grQueryResolutions & grReset(GR_VERTEX_PARAMETER) */
static ConfStatus test_abi_query_resolutions_reset(ConfContext* ctx) {
  GrResolution* res_list = NULL;
  GrResolution tmpl;
  FxI32 bytes_needed, bytes_got, n_entries, i;
  int found_640x480 = 0;

  tmpl.resolution = (GrScreenResolution_t)GR_QUERY_ANY;
  tmpl.refresh = (GrScreenRefresh_t)GR_QUERY_ANY;
  tmpl.numColorBuffers = GR_QUERY_ANY;
  tmpl.numAuxBuffers = GR_QUERY_ANY;

  bytes_needed = grQueryResolutions(&tmpl, NULL);
  if (bytes_needed <= 0 || (bytes_needed % (FxI32)sizeof(GrResolution)) != 0) {
    conf_set_detail(ctx, "grQueryResolutions(&tmpl, NULL) invalid byte count=%ld",
                    (long)bytes_needed);
    return CONF_FAIL;
  }

  n_entries = bytes_needed / (FxI32)sizeof(GrResolution);
  res_list = (GrResolution*)calloc((size_t)n_entries, sizeof(GrResolution));
  if (!res_list) {
    conf_set_detail(ctx, "allocation failed for %ld resolution entries", (long)n_entries);
    return CONF_FAIL;
  }
  bytes_got = grQueryResolutions(&tmpl, res_list);
  if (bytes_got <= 0) {
    free(res_list);
    conf_set_detail(ctx, "grQueryResolutions populate failed (%ld)", (long)bytes_got);
    return CONF_FAIL;
  }
  for (i = 0; i < n_entries; ++i) {
    if (res_list[i].resolution == GR_RESOLUTION_640x480) {
      found_640x480 = 1;
      break;
    }
  }
  free(res_list);
  if (!found_640x480) {
    conf_set_detail(ctx, "GR_RESOLUTION_640x480 missing among %ld modes", (long)n_entries);
    return CONF_FAIL;
  }

  if (!grReset(GR_VERTEX_PARAMETER)) {
    conf_set_detail(ctx, "grReset(GR_VERTEX_PARAMETER) returned FXFALSE");
    conf_setup_vertex_layout();
    return CONF_WARN;
  }
  /* Always restore shared test vertex layout after grReset(GR_VERTEX_PARAMETER) */
  conf_setup_vertex_layout();

  conf_set_detail(ctx, "modes=%ld (640x480 present) grReset(VERTEX_PARAMETER)=OK",
                  (long)(bytes_needed / (FxI32)sizeof(GrResolution)));
  return CONF_PASS;
}

/* 12. grLoadGammaTable & grGetGammaTableExt round-trip */
static ConfStatus test_abi_gamma_table(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_GetGamma)(FxU32, FxU32*, FxU32*, FxU32*);
  static FxU32 r_set[256], g_set[256], b_set[256];
  static FxU32 r_got[256], g_got[256], b_got[256];
  static FxU32 r_id[256], g_id[256], b_id[256];
  pfn_GetGamma fn_get = NULL;
  GrProc proc;
  FxI32 n_entries = 256;
  FxU32 i;
  int mismatches = 0;

  if (!ctx->caps.has_ext_getgamma) {
    conf_set_detail(ctx, "GETGAMMA extension not advertised");
    return CONF_SKIP;
  }
  proc = grGetProcAddress("grGetGammaTableExt");
  if (!proc) {
    conf_set_detail(ctx, "GETGAMMA advertised but grGetGammaTableExt missing");
    return CONF_FAIL;
  }
  memcpy(&fn_get, &proc, sizeof(fn_get));

  if (grGet(GR_GAMMA_TABLE_ENTRIES, sizeof(n_entries), &n_entries) == 0 ||
      n_entries <= 0 || n_entries > 256) {
    n_entries = 256;
  }
  for (i = 0; i < (FxU32)n_entries; ++i) {
    r_id[i] = i;
    g_id[i] = i;
    b_id[i] = i;
    r_set[i] = (i * 3u) / 4u;
    g_set[i] = (i > 10u) ? (i - 10u) : 0u;
    b_set[i] = (i + 15u < 255u) ? (i + 15u) : 255u;
  }

  grLoadGammaTable((FxU32)n_entries, r_set, g_set, b_set);
  memset(r_got, 0, sizeof(r_got));
  memset(g_got, 0, sizeof(g_got));
  memset(b_got, 0, sizeof(b_got));
  fn_get((FxU32)n_entries, r_got, g_got, b_got);

  for (i = 0; i < (FxU32)n_entries; ++i) {
    if (abs((int)r_got[i] - (int)r_set[i]) > 2 ||
        abs((int)g_got[i] - (int)g_set[i]) > 2 ||
        abs((int)b_got[i] - (int)b_set[i]) > 2) {
      mismatches++;
    }
  }

  /* Restore identity gamma ramp cleanly */
  grLoadGammaTable((FxU32)n_entries, r_id, g_id, b_id);

  if (mismatches > 0) {
    conf_set_detail(ctx, "%d gamma LUT entries mismatched (e.g. idx128 got %lu/%lu/%lu exp %lu/%lu/%lu)",
                    mismatches, (unsigned long)r_got[128], (unsigned long)g_got[128],
                    (unsigned long)b_got[128], (unsigned long)r_set[128],
                    (unsigned long)g_set[128], (unsigned long)b_set[128]);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "%ld-entry gamma LUT round-trip verified", (long)n_entries);
  return CONF_PASS;
}
#endif

/* 13. GrColorFormat_t channel packing (ABGR, RGBA, BGRA) via destructive reopen */
static ConfStatus test_colorfmt_abgr_rgba_bgra(ConfContext* ctx) {
  typedef struct {
    GrColorFormat_t fmt;
    const char* name;
    GrColor_t clr_blue;
    GrColor_t cval_green;
  } ColorFmtSpec;
  /* Cross-checked against 3dfx Ref Manual + cvg/h3/h5 _grSwizzleColor:
   *   ABGR: 0xAABBGGRR
   *   RGBA: 0xRRGGBBAA
   *   BGRA: 0xBBGGRRAA */
  static const ColorFmtSpec kSpecs[] = {
    { GR_COLORFORMAT_ABGR, "ABGR", 0xFFFF0000u, 0xFF00FF00u },
    { GR_COLORFORMAT_RGBA, "RGBA", 0x0000FFFFu, 0x00FF00FFu },
    { GR_COLORFORMAT_BGRA, "BGRA", 0xFF0000FFu, 0x00FF00FFu }
  };
  int i;
  char fail_buf[256];
  fail_buf[0] = '\0';

  for (i = 0; i < 3; ++i) {
    uint16_t px_clr = 0, px_quad = 0;
    if (!conf_open_window_fmt(ctx, kSpecs[i].fmt, GR_ORIGIN_UPPER_LEFT)) {
      conf_open_window(ctx, GR_ORIGIN_UPPER_LEFT);
      conf_set_detail(ctx, "grSstWinOpen failed for %s", kSpecs[i].name);
      return CONF_FAIL;
    }
    grBufferClear(kSpecs[i].clr_blue, 0, GR_WDEPTHVALUE_FARTHEST);
    grConstantColorValue(kSpecs[i].cval_green);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 0, 0, 0, 255);
    conf_finish();

    if (!conf_read_backbuffer_pixel(ctx,  50,  50, &px_clr) ||
        !conf_read_backbuffer_pixel(ctx, 150, 150, &px_quad)) {
      conf_open_window(ctx, GR_ORIGIN_UPPER_LEFT);
      conf_set_detail(ctx, "readback failed for %s", kSpecs[i].name);
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(px_clr, 0, 0, 255, 8) ||
        !conf_rgb565_near(px_quad, 0, 255, 0, 8)) {
      snprintf(fail_buf + strlen(fail_buf), sizeof(fail_buf) - strlen(fail_buf),
               "%s(clr=0x%04x,quad=0x%04x) ",
               kSpecs[i].name, (unsigned)px_clr, (unsigned)px_quad);
    }
  }

  /* Restore canonical ARGB UPPER_LEFT cleanly */
  conf_open_window(ctx, GR_ORIGIN_UPPER_LEFT);

  if (fail_buf[0] != '\0') {
    conf_set_detail(ctx, "colorfmt channel mismatch: %s", fail_buf);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "ABGR/RGBA/BGRA grBufferClear & grConstantColorValue verified");
  return CONF_PASS;
}

/* 11. guGammaCorrectionRGB (Glide 2.x & 3.x) */
static ConfStatus test_abi_gamma_correction_rgb(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_GuGammaRGB)(FxFloat, FxFloat, FxFloat);
  pfn_GuGammaRGB fn_gamma = NULL;
#if GLIDE_VERSION == 2 && (defined(__DOS__) || defined(__MSDOS__))
  if (G2_HAS_OPTIONAL_FUNC(guGammaCorrectionRGB)) {
    fn_gamma = guGammaCorrectionRGB;
  }
#elif defined(_WIN32)
  {
    HMODULE mod = GetModuleHandleA(GLIDE_VERSION == 3 ? "glide3x.dll" : "glide2x.dll");
    if (mod) {
      FARPROC p = GetProcAddress(mod, "_guGammaCorrectionRGB@12");
      if (!p) p = GetProcAddress(mod, "guGammaCorrectionRGB");
      if (p) memcpy(&fn_gamma, &p, sizeof(fn_gamma));
    }
  }
#else
  {
    void* p = dlsym(RTLD_DEFAULT, "guGammaCorrectionRGB");
    if (p) memcpy(&fn_gamma, &p, sizeof(fn_gamma));
  }
#endif
  if (!fn_gamma) {
    conf_set_detail(ctx, "guGammaCorrectionRGB not exported");
    return CONF_SKIP;
  }
  fn_gamma(1.5f, 1.2f, 0.9f);
  fn_gamma(1.0f, 1.0f, 1.0f);
#if GLIDE_VERSION == 2
  if (G2_HAS_OPTIONAL_FUNC(grGammaCorrectionValue)) {
    grGammaCorrectionValue(1.0f);
  }
#endif
  if (ctx->caps.lfb_readback_ok) {
    uint16_t px = 0;
    conf_reset_render_state(ctx);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
    grConstantColorValue(0xFFFF0000u);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    conf_draw_quad(20, 20, 100, 100, 0.0f, 1.0f, 0, 0, 0, 255);
    conf_finish();
    if (conf_read_backbuffer_pixel(ctx, 60, 60, &px) &&
        !conf_rgb565_near(px, 255, 0, 0, 16)) {
      conf_set_detail(ctx, "post-gamma restore corrupted pixel=0x%04x expected Red(0xf800)", (unsigned)px);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "guGammaCorrectionRGB apply & restore verified");
  return CONF_PASS;
}

#if GLIDE_VERSION == 3
/* 12. grGlideGetVertexLayout / grGlideSetVertexLayout round-trip */
static ConfStatus test_state_vertex_layout_roundtrip(ConfContext* ctx) {
  static uint8_t saved_layout[1024];
  uint16_t px = 0;

  conf_reset_render_state(ctx);
  memset(saved_layout, 0, sizeof(saved_layout));
  grGlideGetVertexLayout(saved_layout);

  /* Mutate layout to XY-only, then restore full ConfVertex layout */
  grReset(GR_VERTEX_PARAMETER);
  grVertexLayout(GR_PARAM_XY, offsetof(ConfVertex, x), GR_PARAM_ENABLE);
  grGlideSetVertexLayout(saved_layout);

  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(20, 20, 100, 100, 0.0f, 1.0f, 0, 255, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 60, 60, &px)) return CONF_FAIL;
  if (!conf_rgb565_near(px, 0, 255, 0, 10)) {
    conf_set_detail(ctx, "post-restore pixel=0x%04x expected Green(0,255,0)", (unsigned)px);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grGlideGetVertexLayout/SetVertexLayout restored RGB layout");
  return CONF_PASS;
}
#endif

static const ConfTestCase kAbiTests[] = {
  { "abi.export_coverage",       "abi",   "Canonical public ABI export inventory",    0, test_abi_export_coverage,       0 },
  { "abi.version_string",        "abi",   "Version & identity strings",               0, test_abi_version_string,        0 },
  { "abi.hw_query_invariants",   "abi",   "Hardware query invariants",                0, test_abi_hw_query_invariants,     0 },
  { "abi.screen_dimensions",     "abi",   "Screen dimensions (640x480)",              0, test_abi_screen_dimensions,       0 },
  { "abi.tex_address_range",     "abi",   "TMU min/max texture address & alignment",  0, test_abi_tex_address_range,       0 },
  { "abi.tex_calc_mem_required", "abi",   "grTexCalcMemRequired sizing & 8B align",   0, test_abi_tex_calc_mem_required,   0 },
  { "abi.fog_table_math",        "abi",   "guFogTableIndexToW & guFogGenerateExp",    0, test_abi_fog_table_math,          0 },
  { "abi.optional_exports",      "abi",   "Optional exports / extensions inventory",  0, test_abi_optional_exports,        0 },
  { "abi.gamma_correction_rgb",  "abi",   "guGammaCorrectionRGB apply & restore",     0, test_abi_gamma_correction_rgb,    1 },
#if GLIDE_VERSION == 3
  { "abi.query_resolutions_reset","abi",  "grQueryResolutions & grReset(VERTEX)",     0, test_abi_query_resolutions_reset, 0 },
  { "abi.gamma_table",           "abi",   "grLoadGammaTable & grGetGammaTableExt",    0, test_abi_gamma_table,           0 },
  { "state.vertex_layout_roundtrip","state","grGlideGet/SetVertexLayout round-trip",  1, test_state_vertex_layout_roundtrip, 0 },
#endif
  { "state.win_reopen",          "state", "grSstWinClose -> grSstWinOpen lifecycle",  1, test_state_win_reopen,            1 },
  { "colorfmt.abgr_rgba_bgra",   "state", "GR_COLORFORMAT_ABGR/RGBA/BGRA packing",    1, test_colorfmt_abgr_rgba_bgra,     1 },
  { "state.get_set_roundtrip",   "state", "grGlideGetState/SetState render restore",  1, test_state_get_set_roundtrip,     0 },
  { "state.get_set_full_roundtrip","state","grGlideGetState/SetState full pipeline",  1, test_state_get_set_full_roundtrip,0 },
  { "state.disable_all_effects", "state", "grDisableAllEffects clears 5 stages",      1, test_state_disable_all_effects,   0 },
  { "state.swap_and_stats",      "state", "grBufferSwap(0) frontbuffer & Tri/Perf",   1, test_state_swap_and_stats,        0 },
  { "state.render_buffer_front_draw","state","grRenderBuffer(FRONTBUFFER) direct draw",1, test_state_render_buffer_front_draw, 0 }
};

const ConfTestCase* conf_get_abi_tests(int* out_count) {
  *out_count = (int)(sizeof(kAbiTests) / sizeof(kAbiTests[0]));
  return kAbiTests;
}
