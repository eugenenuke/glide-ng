/*
 * Portable Glide 2.x / 3.x API binding header for glide-ng CLI tools.
 *
 * - On Linux: directly includes <glide.h> (Glide 2.x or Glide 3.x depending on
 *   GLIDE_VERSION) and links libglide2x.so / libglide3x.so. Uses dlsym for
 *   optional grGetString() on Glide 2.x so pure Glide 2.x libraries work too.
 * - On DOS (Open Watcom v2 + CauseWay): includes <glide.h> with
 *   FX_GLIDE_NO_FUNC_PROTO and dynamically loads GLIDE2X.OVL (current dir,
 *   then DOS PATH directories, then Z:\GLIDE2X.OVL / Z:\SYSTEM\GLIDE2X.OVL)
 *   via CauseWay INT 31h AX=FF2Ah + cwdll.h. Supports HLE passthrough OVLs
 *   (no entry point), authentic 3dfx hardware OVLs (Watcom/DOS4GW cstrtdll
 *   startup with flat DS + INT 21h AX=25E9h PSP handshake), and native
 *   CauseWay DLLs. Resolves __stdcall exports using uppercase _GR...@N first,
 *   falling back to mixed-case _gr...@N for broad OVL compatibility.
 * - On Windows (_WIN32): dynamically loads glide2x.dll (or glide3x.dll) via
 *   LoadLibraryA / GetProcAddress.
 *
 * Define GLIDE_TOOL_LOADER_IMPLEMENTATION in exactly ONE .c file per binary.
 */
#ifndef GLIDE2_DOS_OVL_H
#define GLIDE2_DOS_OVL_H

#ifndef GLIDE_VERSION
#  define GLIDE_VERSION 2
#endif

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#if defined(__DOS__) || defined(__MSDOS__) || (defined(_WIN32) && GLIDE_VERSION == 2)
#  define FX_GLIDE_NO_FUNC_PROTO 1
#  include <glide.h>
#  if defined(__DOS__) || defined(__MSDOS__)
#    include <cwdll.h>
#    include <dos.h>
#    include <stdlib.h>
#  else
#    ifndef WIN32_LEAN_AND_MEAN
#      define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h>
#  endif
#else
#  if defined(_WIN32)
#    ifndef WIN32_LEAN_AND_MEAN
#      define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h>
#  elif defined(__linux__) || defined(__unix__)
#    ifndef _GNU_SOURCE
#      define _GNU_SOURCE
#    endif
#    include <dlfcn.h>
#  endif
#  include <glide.h>
#endif

/* Glide 3.x / extended Glide 2.x grGetString pnames (safe constants even on
 * pure Glide 2.x headers where these may not be defined). */
#ifndef GR_EXTENSION
#  define GR_EXTENSION 0xa0
#endif
#ifndef GR_HARDWARE
#  define GR_HARDWARE  0xa1
#endif
#ifndef GR_RENDERER
#  define GR_RENDERER  0xa2
#endif
#ifndef GR_VENDOR
#  define GR_VENDOR    0xa3
#endif
#ifndef GR_VERSION
#  define GR_VERSION   0xa4
#endif

#if defined(__DOS__) || defined(__MSDOS__) || (defined(_WIN32) && GLIDE_VERSION == 2)

/* Every Glide 2.x entry point used across glide_info and glide_bench.
 * Format: X(ret, name, upper_sym, mixed_sym, params)
 * Byte counts verified directly via `wdump -x` against DOSBox/OpenGlide
 * GLIDE2X.OVL and authentic 3dfx Glide 2.x __stdcall ABI.
 */
#define GLIDE2_OVL_REQUIRED_FUNCS_X(X)                                                                 \
  X(void,   grGlideInit,               "_GRGLIDEINIT@0",               "_grGlideInit@0",               (void)) \
  X(void,   grGlideShutdown,           "_GRGLIDESHUTDOWN@0",           "_grGlideShutdown@0",           (void)) \
  X(void,   grGlideGetVersion,         "_GRGLIDEGETVERSION@4",         "_grGlideGetVersion@4",         (char version[80])) \
  X(FxBool, grSstQueryHardware,        "_GRSSTQUERYHARDWARE@4",        "_grSstQueryHardware@4",        (GrHwConfiguration* hwconfig)) \
  X(void,   grSstSelect,               "_GRSSTSELECT@4",               "_grSstSelect@4",               (int which_sst)) \
  X(FxBool, grSstWinOpen,              "_GRSSTWINOPEN@28",             "_grSstWinOpen@28",             (FxU32 hWnd, GrScreenResolution_t res, GrScreenRefresh_t ref, GrColorFormat_t fmt, GrOriginLocation_t org, int nCol, int nAux)) \
  X(void,   grSstWinClose,             "_GRSSTWINCLOSE@0",             "_grSstWinClose@0",             (void)) \
  X(FxU32,  grSstScreenWidth,          "_GRSSTSCREENWIDTH@0",          "_grSstScreenWidth@0",          (void)) \
  X(FxU32,  grSstScreenHeight,         "_GRSSTSCREENHEIGHT@0",         "_grSstScreenHeight@0",         (void)) \
  X(void,   grBufferClear,             "_GRBUFFERCLEAR@12",            "_grBufferClear@12",            (GrColor_t color, GrAlpha_t alpha, FxU16 depth)) \
  X(void,   grBufferSwap,              "_GRBUFFERSWAP@4",              "_grBufferSwap@4",              (int swap_interval)) \
  X(void,   grRenderBuffer,            "_GRRENDERBUFFER@4",            "_grRenderBuffer@4",            (GrBuffer_t buffer)) \
  X(void,   grClipWindow,              "_GRCLIPWINDOW@16",             "_grClipWindow@16",             (FxU32 minx, FxU32 miny, FxU32 maxx, FxU32 maxy)) \
  X(void,   grCullMode,                "_GRCULLMODE@4",                "_grCullMode@4",                (GrCullMode_t mode)) \
  X(void,   grDitherMode,              "_GRDITHERMODE@4",              "_grDitherMode@4",              (GrDitherMode_t mode)) \
  X(void,   grColorMask,               "_GRCOLORMASK@8",               "_grColorMask@8",               (FxBool rgb, FxBool a)) \
  X(void,   grDepthBufferMode,         "_GRDEPTHBUFFERMODE@4",         "_grDepthBufferMode@4",         (GrDepthBufferMode_t mode)) \
  X(void,   grDepthBufferFunction,     "_GRDEPTHBUFFERFUNCTION@4",     "_grDepthBufferFunction@4",     (GrCmpFnc_t func)) \
  X(void,   grDepthMask,               "_GRDEPTHMASK@4",               "_grDepthMask@4",               (FxBool mask)) \
  X(void,   grColorCombine,            "_GRCOLORCOMBINE@20",           "_grColorCombine@20",           (GrCombineFunction_t func, GrCombineFactor_t factor, GrCombineLocal_t local, GrCombineOther_t other, FxBool invert)) \
  X(void,   grAlphaCombine,            "_GRALPHACOMBINE@20",           "_grAlphaCombine@20",           (GrCombineFunction_t func, GrCombineFactor_t factor, GrCombineLocal_t local, GrCombineOther_t other, FxBool invert)) \
  X(void,   grAlphaBlendFunction,      "_GRALPHABLENDFUNCTION@16",     "_grAlphaBlendFunction@16",     (GrAlphaBlendFnc_t rgb_sf, GrAlphaBlendFnc_t rgb_df, GrAlphaBlendFnc_t alpha_sf, GrAlphaBlendFnc_t alpha_df)) \
  X(void,   grAlphaTestFunction,       "_GRALPHATESTFUNCTION@4",       "_grAlphaTestFunction@4",       (GrCmpFnc_t func)) \
  X(void,   grAlphaTestReferenceValue, "_GRALPHATESTREFERENCEVALUE@4", "_grAlphaTestReferenceValue@4", (GrAlpha_t value)) \
  X(void,   grConstantColorValue,      "_GRCONSTANTCOLORVALUE@4",      "_grConstantColorValue@4",      (GrColor_t value)) \
  X(void,   grChromakeyMode,           "_GRCHROMAKEYMODE@4",           "_grChromakeyMode@4",           (GrChromakeyMode_t mode)) \
  X(void,   grChromakeyValue,          "_GRCHROMAKEYVALUE@4",          "_grChromakeyValue@4",          (GrColor_t value)) \
  X(void,   grFogMode,                 "_GRFOGMODE@4",                 "_grFogMode@4",                 (GrFogMode_t mode)) \
  X(void,   grFogColorValue,           "_GRFOGCOLORVALUE@4",           "_grFogColorValue@4",           (GrColor_t fogcolor)) \
  X(void,   grFogTable,                "_GRFOGTABLE@4",                "_grFogTable@4",                (const GrFog_t ft[GR_FOG_TABLE_SIZE])) \
  X(void,   grDrawTriangle,            "_GRDRAWTRIANGLE@12",           "_grDrawTriangle@12",           (const GrVertex* a, const GrVertex* b, const GrVertex* c)) \
  X(void,   grDrawPolygonVertexList,   "_GRDRAWPOLYGONVERTEXLIST@8",   "_grDrawPolygonVertexList@8",   (int nverts, const GrVertex vlist[])) \
  X(FxU32,  grTexMinAddress,           "_GRTEXMINADDRESS@4",           "_grTexMinAddress@4",           (GrChipID_t tmu)) \
  X(FxU32,  grTexMaxAddress,           "_GRTEXMAXADDRESS@4",           "_grTexMaxAddress@4",           (GrChipID_t tmu)) \
  X(FxU32,  grTexCalcMemRequired,      "_GRTEXCALCMEMREQUIRED@16",     "_grTexCalcMemRequired@16",     (GrLOD_t lodmin, GrLOD_t lodmax, GrAspectRatio_t aspect, GrTextureFormat_t fmt)) \
  X(FxU32,  grTexTextureMemRequired,   "_GRTEXTEXTUREMEMREQUIRED@8",   "_grTexTextureMemRequired@8",   (FxU32 evenOdd, GrTexInfo* info)) \
  X(void,   grTexDownloadMipMap,       "_GRTEXDOWNLOADMIPMAP@16",      "_grTexDownloadMipMap@16",      (GrChipID_t tmu, FxU32 startAddress, FxU32 evenOdd, GrTexInfo* info)) \
  X(void,   grTexDownloadTable,        "_GRTEXDOWNLOADTABLE@12",       "_grTexDownloadTable@12",       (GrChipID_t tmu, GrTexTable_t type, void* data)) \
  X(void,   grTexSource,               "_GRTEXSOURCE@16",              "_grTexSource@16",              (GrChipID_t tmu, FxU32 startAddress, FxU32 evenOdd, GrTexInfo* info)) \
  X(void,   grTexCombine,              "_GRTEXCOMBINE@28",             "_grTexCombine@28",             (GrChipID_t tmu, GrCombineFunction_t rgb_fn, GrCombineFactor_t rgb_fac, GrCombineFunction_t a_fn, GrCombineFactor_t a_fac, FxBool rgb_inv, FxBool a_inv)) \
  X(void,   grTexFilterMode,           "_GRTEXFILTERMODE@12",          "_grTexFilterMode@12",          (GrChipID_t tmu, GrTextureFilterMode_t minfilter, GrTextureFilterMode_t magfilter)) \
  X(void,   grTexClampMode,            "_GRTEXCLAMPMODE@12",           "_grTexClampMode@12",           (GrChipID_t tmu, GrTextureClampMode_t s_clamp, GrTextureClampMode_t t_clamp)) \
  X(void,   grTexMipMapMode,           "_GRTEXMIPMAPMODE@12",          "_grTexMipMapMode@12",          (GrChipID_t tmu, GrMipMapMode_t mode, FxBool lodBlend)) \
  X(void,   grTexLodBiasValue,         "_GRTEXLODBIASVALUE@8",         "_grTexLodBiasValue@8",         (GrChipID_t tmu, float bias)) \
  X(FxBool, grLfbLock,                 "_GRLFBLOCK@24",                "_grLfbLock@24",                (GrLock_t type, GrBuffer_t buffer, GrLfbWriteMode_t writeMode, GrOriginLocation_t origin, FxBool pixelPipeline, GrLfbInfo_t* info)) \
  X(FxBool, grLfbUnlock,               "_GRLFBUNLOCK@8",               "_grLfbUnlock@8",               (GrLock_t type, GrBuffer_t buffer)) \
  X(FxBool, grLfbReadRegion,           "_GRLFBREADREGION@28",          "_grLfbReadRegion@28",          (GrBuffer_t src_buffer, FxU32 src_x, FxU32 src_y, FxU32 src_width, FxU32 src_height, FxU32 dst_stride, void* dst_data)) \
  X(FxBool, grLfbWriteRegion,          "_GRLFBWRITEREGION@32",         "_grLfbWriteRegion@32",         (GrBuffer_t dst_buffer, FxU32 dst_x, FxU32 dst_y, GrLfbSrcFmt_t src_format, FxU32 src_width, FxU32 src_height, FxI32 src_stride, void* src_data)) \
  X(void,   grDisableAllEffects,       "_GRDISABLEALLEFFECTS@0",       "_grDisableAllEffects@0",       (void)) \
  X(void,   grSstIdle,                 "_GRSSTIDLE@0",                 "_grSstIdle@0",                 (void))

/* Generic function-pointer return type for optional grGetProcAddress probing */
typedef void (FX_CALL *gtool_any_proc_fn)(void);

/* Optional Glide 2.x entry points (may be absent on older 2.1/2.4 OVL builds) */
#define GLIDE2_OVL_OPTIONAL_FUNCS_X(X)                                                                 \
  X(FxBool,            grSstQueryBoards,                "_GRSSTQUERYBOARDS@4",                "_grSstQueryBoards@4",                (GrHwConfiguration* hwconfig)) \
  X(FxU32,             guTexMemQueryAvail,              "_GUTEXMEMQUERYAVAIL@4",              "_guTexMemQueryAvail@4",              (GrChipID_t tmu)) \
  X(void,              guTexMemReset,                   "_GUTEXMEMRESET@0",                   "_guTexMemReset@0",                   (void)) \
  X(void,              guFogGenerateExp,                "_GUFOGGENERATEEXP@8",                "_guFogGenerateExp@8",                (GrFog_t fogtable[GR_FOG_TABLE_SIZE], float density)) \
  X(void,              guFogGenerateLinear,             "_GUFOGGENERATELINEAR@12",            "_guFogGenerateLinear@12",            (GrFog_t fogtable[GR_FOG_TABLE_SIZE], float nearZ, float farZ)) \
  X(float,             guFogTableIndexToW,              "_GUFOGTABLEINDEXTOW@4",              "_guFogTableIndexToW@4",              (int i)) \
  X(void,              guColorCombineFunction,          "_GUCOLORCOMBINEFUNCTION@4",          "_guColorCombineFunction@4",          (GrColorCombineFnc_t fnc)) \
  X(void,              guAlphaSource,                   "_GUALPHASOURCE@4",                   "_guAlphaSource@4",                   (GrAlphaSource_t mode)) \
  X(void,              grGammaCorrectionValue,          "_GRGAMMACORRECTIONVALUE@4",          "_grGammaCorrectionValue@4",          (float value)) \
  X(void,              grGlideShamelessPlug,            "_GRGLIDESHAMELESSPLUG@4",            "_grGlideShamelessPlug@4",            (const FxBool on)) \
  X(void,              grSplash,                        "_GRSPLASH@20",                       "_grSplash@20",                       (float x, float y, float width, float height, FxU32 frame)) \
  X(void,              grTexDetailControl,              "_GRTEXDETAILCONTROL@16",             "_grTexDetailControl@16",             (GrChipID_t tmu, int lod_bias, FxU8 detail_scale, float detail_max)) \
  X(void,              grGlideGetState,                 "_GRGLIDEGETSTATE@4",                 "_grGlideGetState@4",                 (GrState* state)) \
  X(void,              grGlideSetState,                 "_GRGLIDESETSTATE@4",                 "_grGlideSetState@4",                 (const GrState* state)) \
  X(void,              grDepthBiasLevel,                "_GRDEPTHBIASLEVEL@4",                "_grDepthBiasLevel@4",                (FxI16 level)) \
  X(void,              grTexDownloadMipMapLevel,        "_GRTEXDOWNLOADMIPMAPLEVEL@32",       "_grTexDownloadMipMapLevel@32",       (GrChipID_t tmu, FxU32 startAddress, GrLOD_t thisLod, GrLOD_t largeLod, GrAspectRatio_t aspectRatio, GrTextureFormat_t format, FxU32 evenOdd, void* data)) \
  X(void,              grTexDownloadMipMapLevelPartial, "_GRTEXDOWNLOADMIPMAPLEVELPARTIAL@40","_grTexDownloadMipMapLevelPartial@40",(GrChipID_t tmu, FxU32 startAddress, GrLOD_t thisLod, GrLOD_t largeLod, GrAspectRatio_t aspectRatio, GrTextureFormat_t format, FxU32 evenOdd, void* data, int start, int end)) \
  X(void,              grTexDownloadTablePartial,       "_GRTEXDOWNLOADTABLEPARTIAL@20",      "_grTexDownloadTablePartial@20",      (GrChipID_t tmu, GrTexTable_t type, void* data, int start, int end)) \
  X(void,              grDrawPoint,                     "_GRDRAWPOINT@4",                     "_grDrawPoint@4",                     (const GrVertex* pt)) \
  X(void,              grDrawLine,                      "_GRDRAWLINE@8",                      "_grDrawLine@8",                      (const GrVertex* v1, const GrVertex* v2)) \
  X(void,              grSstOrigin,                     "_GRSSTORIGIN@4",                     "_grSstOrigin@4",                     (GrOriginLocation_t origin)) \
  X(void,              grLfbConstantAlpha,              "_GRLFBCONSTANTALPHA@4",              "_grLfbConstantAlpha@4",              (GrAlpha_t alpha)) \
  X(void,              grLfbConstantDepth,              "_GRLFBCONSTANTDEPTH@4",              "_grLfbConstantDepth@4",              (FxU16 depth)) \
  X(void,              grLfbWriteColorFormat,           "_GRLFBWRITECOLORFORMAT@4",           "_grLfbWriteColorFormat@4",           (GrColorFormat_t colorFormat)) \
  X(FxU32,             grSstStatus,                     "_GRSSTSTATUS@0",                     "_grSstStatus@0",                     (void)) \
  X(void,              guFogGenerateExp2,               "_GUFOGGENERATEEXP2@8",               "_guFogGenerateExp2@8",               (GrFog_t fogtable[GR_FOG_TABLE_SIZE], float density)) \
  X(GrMipMapId_t,      guTexAllocateMemory,             "_GUTEXALLOCATEMEMORY@60",            "_guTexAllocateMemory@60",            (GrChipID_t tmu, FxU8 odd_even_mask, int width, int height, GrTextureFormat_t fmt, GrMipMapMode_t mm_mode, GrLOD_t smallest_lod, GrLOD_t largest_lod, GrAspectRatio_t aspect, GrTextureClampMode_t s_clamp_mode, GrTextureClampMode_t t_clamp_mode, GrTextureFilterMode_t minfilter_mode, GrTextureFilterMode_t magfilter_mode, float lod_bias, FxBool trilinear)) \
  X(void,              guTexDownloadMipMap,             "_GUTEXDOWNLOADMIPMAP@12",            "_guTexDownloadMipMap@12",            (GrMipMapId_t mmid, const void* src, const GuNccTable* table)) \
  X(void,              guTexSource,                     "_GUTEXSOURCE@4",                     "_guTexSource@4",                     (GrMipMapId_t id)) \
  X(void,              guTexCombineFunction,            "_GUTEXCOMBINEFUNCTION@8",            "_guTexCombineFunction@8",            (GrChipID_t tmu, GrTextureCombineFnc_t fnc)) \
  X(GrMipMapId_t,      guTexGetCurrentMipMap,           "_GUTEXGETCURRENTMIPMAP@4",           "_guTexGetCurrentMipMap@4",           (GrChipID_t tmu)) \
  X(GrMipMapInfo*,     guTexGetMipMapInfo,              "_GUTEXGETMIPMAPINFO@4",              "_guTexGetMipMapInfo@4",              (GrMipMapId_t mmid)) \
  X(void,              grTexNCCTable,                   "_GRTEXNCCTABLE@8",                   "_grTexNCCTable@8",                   (GrChipID_t tmu, GrNCCTable_t table)) \
  X(void,              grTexMultibase,                  "_GRTEXMULTIBASE@8",                  "_grTexMultibase@8",                  (GrChipID_t tmu, FxBool enable)) \
  X(void,              grTexMultibaseAddress,           "_GRTEXMULTIBASEADDRESS@20",          "_grTexMultibaseAddress@20",          (GrChipID_t tmu, GrTexBaseRange_t range, FxU32 startAddress, FxU32 evenOdd, GrTexInfo* info)) \
  X(void,              grDrawPolygon,                   "_GRDRAWPOLYGON@12",                  "_grDrawPolygon@12",                  (int nverts, const int ilist[], const GrVertex vlist[])) \
  X(void,              grAADrawTriangle,                "_GRAADRAWTRIANGLE@24",               "_grAADrawTriangle@24",               (const GrVertex* a, const GrVertex* b, const GrVertex* c, FxBool ab_antialias, FxBool bc_antialias, FxBool ca_antialias)) \
  X(void,              grAADrawLine,                    "_GRAADRAWLINE@8",                    "_grAADrawLine@8",                    (const GrVertex* v1, const GrVertex* v2)) \
  X(void,              grAADrawPoint,                   "_GRAADRAWPOINT@4",                   "_grAADrawPoint@4",                   (const GrVertex* pt)) \
  X(void,              grAADrawPolygon,                 "_GRAADRAWPOLYGON@12",                "_grAADrawPolygon@12",                (const int nverts, const int ilist[], const GrVertex vlist[])) \
  X(void,              grAADrawPolygonVertexList,       "_GRAADRAWPOLYGONVERTEXLIST@8",       "_grAADrawPolygonVertexList@8",       (const int nverts, const GrVertex vlist[])) \
  X(void,              grDrawPlanarPolygon,             "_GRDRAWPLANARPOLYGON@12",            "_grDrawPlanarPolygon@12",            (int nverts, const int ilist[], const GrVertex vlist[])) \
  X(void,              grDrawPlanarPolygonVertexList,   "_GRDRAWPLANARPOLYGONVERTEXLIST@8",   "_grDrawPlanarPolygonVertexList@8",   (int nverts, const GrVertex vlist[])) \
  X(void,              guDrawTriangleWithClip,          "_GUDRAWTRIANGLEWITHCLIP@12",         "_guDrawTriangleWithClip@12",         (const GrVertex* a, const GrVertex* b, const GrVertex* c)) \
  X(void,              guDrawPolygonVertexListWithClip, "_GUDRAWPOLYGONVERTEXLISTWITHCLIP@8", "_guDrawPolygonVertexListWithClip@8", (int nverts, const GrVertex vlist[])) \
  X(void,              guAADrawTriangleWithClip,        "_GUAADRAWTRIANGLEWITHCLIP@12",       "_guAADrawTriangleWithClip@12",       (const GrVertex* a, const GrVertex* b, const GrVertex* c)) \
  X(void,              grConstantColorValue4,           "_GRCONSTANTCOLORVALUE4@16",          "_grConstantColorValue4@16",          (float a, float r, float g, float b)) \
  X(void,              grAlphaControlsITRGBLighting,    "_GRALPHACONTROLSITRGBLIGHTING@4",    "_grAlphaControlsITRGBLighting@4",    (FxBool enable)) \
  X(void,              grTexCombineFunction,            "_GRTEXCOMBINEFUNCTION@8",            "_grTexCombineFunction@8",            (GrChipID_t tmu, GrTextureCombineFnc_t fnc)) \
  X(FxBool,            guTexChangeAttributes,           "_GUTEXCHANGEATTRIBUTES@48",          "_guTexChangeAttributes@48",          (GrMipMapId_t mmid, int width, int height, GrTextureFormat_t fmt, GrMipMapMode_t mm_mode, GrLOD_t smallest_lod, GrLOD_t largest_lod, GrAspectRatio_t aspect, GrTextureClampMode_t s_clamp_mode, GrTextureClampMode_t t_clamp_mode, GrTextureFilterMode_t minFilterMode, GrTextureFilterMode_t magFilterMode)) \
  X(void,              guTexDownloadMipMapLevel,        "_GUTEXDOWNLOADMIPMAPLEVEL@12",       "_guTexDownloadMipMapLevel@12",       (GrMipMapId_t mmid, GrLOD_t lod, const void** src)) \
  X(FxU32,             guEndianSwapWords,               "_GUENDIANSWAPWORDS@4",               "_guEndianSwapWords@4",               (FxU32 value)) \
  X(FxU16,             guEndianSwapBytes,               "_GUENDIANSWAPBYTES@4",               "_guEndianSwapBytes@4",               (FxU16 value)) \
  X(void,              guFbReadRegion,                  "_GUFBREADREGION@24",                 "_guFbReadRegion@24",                 (const int src_x, const int src_y, const int w, const int h, const void* dst, const int strideInBytes)) \
  X(void,              guFbWriteRegion,                 "_GUFBWRITEREGION@24",                "_guFbWriteRegion@24",                (const int dst_x, const int dst_y, const int w, const int h, const void* src, const int strideInBytes)) \
  X(FxBool,            gu3dfGetInfo,                    "_GU3DFGETINFO@8",                    "_gu3dfGetInfo@8",                    (const char* filename, Gu3dfInfo* info)) \
  X(FxBool,            gu3dfLoad,                       "_GU3DFLOAD@8",                       "_gu3dfLoad@8",                       (const char* filename, Gu3dfInfo* data)) \
  X(void,              guGammaCorrectionRGB,            "_GUGAMMACORRECTIONRGB@12",           "_guGammaCorrectionRGB@12",           (FxFloat red, FxFloat green, FxFloat blue)) \
  X(void,              grHints,                         "_GRHINTS@8",                         "_grHints@8",                         (GrHint_t hintType, FxU32 hintMask)) \
  X(void,              grLfbWriteColorSwizzle,          "_GRLFBWRITECOLORSWIZZLE@8",          "_grLfbWriteColorSwizzle@8",          (FxBool swizzleBytes, FxBool swapWords)) \
  X(const char*,       grGetString,                     "_GRGETSTRING@4",                     "_grGetString@4",                     (FxU32 pname)) \
  X(gtool_any_proc_fn, grGetProcAddress,                "_GRGETPROCADDRESS@4",                "_grGetProcAddress@4",                (char* procName))

#define GLIDE2_DECLARE_PFN_(ret, name, u, m, params) \
  typedef ret (FX_CALL *pfn_##name) params;          \
  extern pfn_##name g_g2ovl_##name;

GLIDE2_OVL_REQUIRED_FUNCS_X(GLIDE2_DECLARE_PFN_)
GLIDE2_OVL_OPTIONAL_FUNCS_X(GLIDE2_DECLARE_PFN_)
#undef GLIDE2_DECLARE_PFN_

/* Route standard Glide 2.x call sites to resolved function pointers */
#define grGlideInit               g_g2ovl_grGlideInit
#define grGlideShutdown           g_g2ovl_grGlideShutdown
#define grGlideGetVersion         g_g2ovl_grGlideGetVersion
#define grSstQueryHardware        g_g2ovl_grSstQueryHardware
#define grSstSelect               g_g2ovl_grSstSelect
#define grSstWinOpen              g_g2ovl_grSstWinOpen
#define grSstWinClose             g_g2ovl_grSstWinClose
#define grSstScreenWidth          g_g2ovl_grSstScreenWidth
#define grSstScreenHeight         g_g2ovl_grSstScreenHeight
#define grBufferClear             g_g2ovl_grBufferClear
#define grBufferSwap              g_g2ovl_grBufferSwap
#define grRenderBuffer            g_g2ovl_grRenderBuffer
#define grClipWindow              g_g2ovl_grClipWindow
#define grCullMode                g_g2ovl_grCullMode
#define grDitherMode              g_g2ovl_grDitherMode
#define grColorMask               g_g2ovl_grColorMask
#define grDepthBufferMode         g_g2ovl_grDepthBufferMode
#define grDepthBufferFunction     g_g2ovl_grDepthBufferFunction
#define grDepthMask               g_g2ovl_grDepthMask
#define grColorCombine            g_g2ovl_grColorCombine
#define grAlphaCombine            g_g2ovl_grAlphaCombine
#define grAlphaBlendFunction      g_g2ovl_grAlphaBlendFunction
#define grAlphaTestFunction       g_g2ovl_grAlphaTestFunction
#define grAlphaTestReferenceValue g_g2ovl_grAlphaTestReferenceValue
#define grConstantColorValue      g_g2ovl_grConstantColorValue
#define grChromakeyMode           g_g2ovl_grChromakeyMode
#define grChromakeyValue          g_g2ovl_grChromakeyValue
#define grFogMode                 g_g2ovl_grFogMode
#define grFogColorValue           g_g2ovl_grFogColorValue
#define grFogTable                g_g2ovl_grFogTable
#define grDrawTriangle            g_g2ovl_grDrawTriangle
#define grDrawPolygonVertexList   g_g2ovl_grDrawPolygonVertexList
#define grTexMinAddress           g_g2ovl_grTexMinAddress
#define grTexMaxAddress           g_g2ovl_grTexMaxAddress
#define grTexCalcMemRequired      g_g2ovl_grTexCalcMemRequired
#define grTexTextureMemRequired   g_g2ovl_grTexTextureMemRequired
#define grTexDownloadMipMap       g_g2ovl_grTexDownloadMipMap
#define grTexDownloadTable        g_g2ovl_grTexDownloadTable
#define grTexSource               g_g2ovl_grTexSource
#define grTexCombine              g_g2ovl_grTexCombine
#define grTexFilterMode           g_g2ovl_grTexFilterMode
#define grTexClampMode            g_g2ovl_grTexClampMode
#define grTexMipMapMode           g_g2ovl_grTexMipMapMode
#define grTexLodBiasValue         g_g2ovl_grTexLodBiasValue
#define grLfbLock                 g_g2ovl_grLfbLock
#define grLfbUnlock               g_g2ovl_grLfbUnlock
#define grLfbReadRegion           g_g2ovl_grLfbReadRegion
#define grLfbWriteRegion          g_g2ovl_grLfbWriteRegion
#define grDisableAllEffects       g_g2ovl_grDisableAllEffects
#define grSstIdle                 g_g2ovl_grSstIdle
#define grSstQueryBoards                g_g2ovl_grSstQueryBoards
#define guTexMemQueryAvail              g_g2ovl_guTexMemQueryAvail
#define guTexMemReset                   g_g2ovl_guTexMemReset
#define guFogGenerateExp                g_g2ovl_guFogGenerateExp
#define guFogGenerateLinear             g_g2ovl_guFogGenerateLinear
#define guFogTableIndexToW              g_g2ovl_guFogTableIndexToW
#define guColorCombineFunction          g_g2ovl_guColorCombineFunction
#define guAlphaSource                   g_g2ovl_guAlphaSource
#define grGammaCorrectionValue          g_g2ovl_grGammaCorrectionValue
#define grGlideShamelessPlug            g_g2ovl_grGlideShamelessPlug
#define grSplash                        g_g2ovl_grSplash
#define grTexDetailControl              g_g2ovl_grTexDetailControl
#define grGlideGetState                 g_g2ovl_grGlideGetState
#define grGlideSetState                 g_g2ovl_grGlideSetState
#define grDepthBiasLevel                g_g2ovl_grDepthBiasLevel
#define grTexDownloadMipMapLevel        g_g2ovl_grTexDownloadMipMapLevel
#define grTexDownloadMipMapLevelPartial g_g2ovl_grTexDownloadMipMapLevelPartial
#define grTexDownloadTablePartial       g_g2ovl_grTexDownloadTablePartial
#define grDrawPoint                     g_g2ovl_grDrawPoint
#define grDrawLine                      g_g2ovl_grDrawLine
#define grSstOrigin                     g_g2ovl_grSstOrigin
#define grLfbConstantAlpha              g_g2ovl_grLfbConstantAlpha
#define grLfbConstantDepth              g_g2ovl_grLfbConstantDepth
#define grLfbWriteColorFormat           g_g2ovl_grLfbWriteColorFormat
#define grSstStatus                     g_g2ovl_grSstStatus
#define guFogGenerateExp2               g_g2ovl_guFogGenerateExp2
#define guTexAllocateMemory             g_g2ovl_guTexAllocateMemory
#define guTexDownloadMipMap             g_g2ovl_guTexDownloadMipMap
#define guTexSource                     g_g2ovl_guTexSource
#define guTexCombineFunction            g_g2ovl_guTexCombineFunction
#define guTexGetCurrentMipMap           g_g2ovl_guTexGetCurrentMipMap
#define guTexGetMipMapInfo              g_g2ovl_guTexGetMipMapInfo
#define grTexNCCTable                   g_g2ovl_grTexNCCTable
#define grTexMultibase                  g_g2ovl_grTexMultibase
#define grTexMultibaseAddress           g_g2ovl_grTexMultibaseAddress
#define grDrawPolygon                   g_g2ovl_grDrawPolygon
#define grAADrawTriangle                g_g2ovl_grAADrawTriangle
#define grAADrawLine                    g_g2ovl_grAADrawLine
#define grAADrawPoint                   g_g2ovl_grAADrawPoint
#define grAADrawPolygon                 g_g2ovl_grAADrawPolygon
#define grAADrawPolygonVertexList       g_g2ovl_grAADrawPolygonVertexList
#define grDrawPlanarPolygon             g_g2ovl_grDrawPlanarPolygon
#define grDrawPlanarPolygonVertexList   g_g2ovl_grDrawPlanarPolygonVertexList
#define guDrawTriangleWithClip          g_g2ovl_guDrawTriangleWithClip
#define guDrawPolygonVertexListWithClip g_g2ovl_guDrawPolygonVertexListWithClip
#define guAADrawTriangleWithClip        g_g2ovl_guAADrawTriangleWithClip
#define grConstantColorValue4           g_g2ovl_grConstantColorValue4
#define grAlphaControlsITRGBLighting    g_g2ovl_grAlphaControlsITRGBLighting
#define grTexCombineFunction            g_g2ovl_grTexCombineFunction
#define guTexChangeAttributes           g_g2ovl_guTexChangeAttributes
#define guTexDownloadMipMapLevel        g_g2ovl_guTexDownloadMipMapLevel
#define guEndianSwapWords               g_g2ovl_guEndianSwapWords
#define guEndianSwapBytes               g_g2ovl_guEndianSwapBytes
#define guFbReadRegion                  g_g2ovl_guFbReadRegion
#define guFbWriteRegion                 g_g2ovl_guFbWriteRegion
#define gu3dfGetInfo                    g_g2ovl_gu3dfGetInfo
#define gu3dfLoad                       g_g2ovl_gu3dfLoad
#define guGammaCorrectionRGB            g_g2ovl_guGammaCorrectionRGB
#define grHints                         g_g2ovl_grHints
#define grLfbWriteColorSwizzle          g_g2ovl_grLfbWriteColorSwizzle

#define G2_HAS_OPTIONAL_FUNC(name) (g_g2ovl_##name != NULL)

extern int gtool_glide_load(char* source_out, size_t source_sz,
                            char* err_out, size_t err_sz);
extern void gtool_glide_unload(void);
extern const char* gtool_glide2_try_get_string(FxU32 pname);
extern int gtool_try_get_proc_address(const char* proc_name);
extern int gtool_probe_symbol(const char* upper_sym, const char* mixed_sym,
                              const char* plain_sym);

#ifdef GLIDE_TOOL_LOADER_IMPLEMENTATION

#define GLIDE2_DEFINE_PFN_(ret, name, u, m, params) pfn_##name g_g2ovl_##name = NULL;
GLIDE2_OVL_REQUIRED_FUNCS_X(GLIDE2_DEFINE_PFN_)
GLIDE2_OVL_OPTIONAL_FUNCS_X(GLIDE2_DEFINE_PFN_)
#undef GLIDE2_DEFINE_PFN_

#if defined(__DOS__) || defined(__MSDOS__)
static void* g_g2ovl_handle = NULL;
static unsigned short g_g2ovl_sel = 0;
static int g_g2ovl_used_cwdll = 0;
static char g_g2ovl_loaded_path[260] = "";

/* Invoke a Watcom/DOS4GW cstrtdll entry point (used by authentic 3dfx hardware
 * GLIDE2X.OVL builds) as a 32-bit near call with flat DS == ES == SS and a
 * 4-byte-aligned stack. All general-purpose and segment registers are saved
 * across the call because Watcom DLL startup clobbers EBX/ES/GS.
 */
extern void cw_call_watcom_dll_entry(unsigned long entry_eip);
#pragma aux cw_call_watcom_dll_entry = \
  "pushad"                             \
  "push ds"                            \
  "push es"                            \
  "push fs"                            \
  "push gs"                            \
  "push ebp"                           \
  "mov ebp, esp"                       \
  "and esp, -4"                        \
  "mov dx, ds"                         \
  "mov es, dx"                         \
  "call eax"                           \
  "mov esp, ebp"                       \
  "pop ebp"                            \
  "pop gs"                             \
  "pop fs"                             \
  "pop es"                             \
  "pop ds"                             \
  "popad"                              \
  parm [eax]                           \
  modify exact [];

static int cw_selector_base_is_zero(unsigned short sel) {
  union REGS regs;
  memset(&regs, 0, sizeof(regs));
  regs.w.ax = 0x0006U; /* DPMI Get Segment Base Address */
  regs.w.bx = sel;
  int386(0x31, &regs, &regs);
  return (!regs.x.cflag && regs.w.cx == 0 && regs.w.dx == 0);
}

/* Detect Watcom/DOS4GW cstrtdll startup code at a flat linear entry point:
 *   - `EB <rel8>` jumping over `"WATCOM..."` to `FB 83 E4 FC` (`sti; and esp, -4`)
 *   - or direct `FB 83 E4 FC` without the copyright banner.
 * Native CauseWay cwlib DLLs instead expect DS=ES=module descriptor and RETF.
 */
static int cw_is_watcom_cstrtdll(unsigned short entry_cs,
                                 unsigned long entry_eip) {
  const unsigned char* ep;
  if (!entry_cs || !entry_eip || !cw_selector_base_is_zero(entry_cs)) {
    return 0;
  }
  ep = (const unsigned char*)entry_eip;
  if (ep[0] == 0xEBU) {
    unsigned int skip = (unsigned int)ep[1];
    const unsigned char* target = ep + 2 + skip;
    if ((skip >= 6 && memcmp(ep + 2, "WATCOM", 6) == 0) ||
        (skip >= 11 && memcmp(ep + 2, "Open Watcom", 11) == 0)) {
      return 1;
    }
    if (target[0] == 0xFBU && target[1] == 0x83U && target[2] == 0xE4U &&
        target[3] == 0xFCU) {
      return 1;
    }
  }
  if (ep[0] == 0xFBU && ep[1] == 0x83U && ep[2] == 0xE4U && ep[3] == 0xFCU) {
    return 1;
  }
  return 0;
}

static void cw_init_watcom_dll(unsigned long entry_eip) {
  union REGS regs;
  struct SREGS sregs;
  unsigned short flat_ds;
  unsigned short psp_sel;
  unsigned short old_e9_es = 0;
  unsigned long old_e9_ebx = 0;

  segread(&sregs);
  flat_ds = sregs.ds;

  /* Obtain protected-mode DOS PSP selector (CauseWay translates INT 21h/62h) */
  memset(&regs, 0, sizeof(regs));
  regs.h.ah = 0x62U;
  int386(0x21, &regs, &regs);
  psp_sel = regs.w.bx;
  if (!psp_sel) {
    psp_sel = (unsigned short)_psp;
  }

  /* Save previous protected-mode INT 0xE9 vector */
  memset(&regs, 0, sizeof(regs));
  memset(&sregs, 0, sizeof(sregs));
  segread(&sregs);
  regs.w.ax = 0x35E9U;
  int386x(0x21, &regs, &regs, &sregs);
  old_e9_es = sregs.es;
  old_e9_ebx = regs.x.ebx;

  /* Publish DOS/4GW Watcom DLL handshake on INT 0xE9:
   *   ES (via DS)  = DOS PSP selector (first word == 0x20CD)
   *   EBX (via EDX) = flat 4GB writable data selector
   */
  memset(&regs, 0, sizeof(regs));
  memset(&sregs, 0, sizeof(sregs));
  segread(&sregs);
  regs.w.ax = 0x25E9U;
  regs.x.edx = (unsigned long)flat_ds;
  sregs.ds = psp_sel;
  int386x(0x21, &regs, &regs, &sregs);

  /* Run the Watcom DLL C runtime startup (near call, flat DS=ES=SS) */
  cw_call_watcom_dll_entry(entry_eip);

  /* Restore previous INT 0xE9 vector if one was installed */
  if (old_e9_es != 0) {
    memset(&regs, 0, sizeof(regs));
    memset(&sregs, 0, sizeof(sregs));
    segread(&sregs);
    regs.w.ax = 0x25E9U;
    regs.x.edx = old_e9_ebx;
    sregs.ds = old_e9_es;
    int386x(0x21, &regs, &regs, &sregs);
  }
}

/* Safe CauseWay LE DLL loader:
 * 1. Loads and relocates the LE module via CauseWay INT 31h AX=FF2Ah
 *    (LoadModule) without invoking its entry point.
 * 2. If entry_cs == 0 (DOSBox/OpenGlide HLE passthrough GLIDE2X.OVL), skips
 *    entry-point invocation entirely.
 * 3. If entry_cs:entry_eip points to Watcom/DOS4GW cstrtdll startup (all
 *    authentic 3dfx hardware GLIDE2X.OVL builds), sets up the INT 21h/25E9h
 *    PSP + flat-DS handshake and invokes it via a near call with flat DS=ES=SS.
 *    (CauseWay's stock cwdll.lib LoadLibrary() passes DS=module descriptor and
 *    expects a RETF CauseWay cwlib entry point, which immediately page-faults
 *    authentic 3dfx hardware OVLs.)
 * 4. Otherwise (native CauseWay cwlib DLL), releases the FF2Ah probe and
 *    delegates to standard CauseWay LoadLibrary().
 */
static void* cw_safe_load_ovl(const char* path, unsigned short* out_sel,
                              int* out_used_cwdll) {
  union REGS regs;
  struct SREGS sregs;
  unsigned short mod_sel;
  unsigned short entry_cs;
  unsigned long entry_eip;
  void* mod_handle;

  if (out_used_cwdll) *out_used_cwdll = 0;
  if (out_sel) *out_sel = 0;

  memset(&regs, 0, sizeof(regs));
  memset(&sregs, 0, sizeof(sregs));
  segread(&sregs);
  regs.w.ax = 0xFF2AU;
  regs.x.edx = (unsigned long)path;
  int386x(0x31, &regs, &regs, &sregs);
  if (regs.x.cflag) {
    return NULL;
  }

  mod_sel = regs.w.si;
  entry_cs = regs.w.cx;
  entry_eip = regs.x.edx;

  if (entry_cs != 0 && !cw_is_watcom_cstrtdll(entry_cs, entry_eip)) {
    /* Native CauseWay DLL entry point: release probe load and use LoadLibrary */
    memset(&regs, 0, sizeof(regs));
    regs.w.ax = 0xFF0FU;
    regs.w.bx = mod_sel;
    int386(0x31, &regs, &regs);
    if (out_used_cwdll) *out_used_cwdll = 1;
    return LoadLibrary(path);
  }

  /* Get linear base address of module descriptor (handle for GetProcAddress) */
  memset(&regs, 0, sizeof(regs));
  regs.w.ax = 0xFF08U;
  regs.w.bx = mod_sel;
  int386(0x31, &regs, &regs);
  if (regs.x.cflag) {
    memset(&regs, 0, sizeof(regs));
    regs.w.ax = 0xFF0FU;
    regs.w.bx = mod_sel;
    int386(0x31, &regs, &regs);
    return NULL;
  }
  mod_handle = (void*)regs.x.edx;

  if (entry_cs != 0) {
    /* Authentic 3dfx Watcom/DOS4GW OVL: initialize its C runtime safely */
    cw_init_watcom_dll(entry_eip);
  }

  if (out_sel) {
    *out_sel = mod_sel;
  }
  return mod_handle;
}

static void cw_safe_free_ovl(unsigned short mod_sel) {
  union REGS regs;
  if (!mod_sel) return;
  memset(&regs, 0, sizeof(regs));
  regs.w.ax = 0xFF0FU;
  regs.w.bx = mod_sel;
  int386(0x31, &regs, &regs);
}

static int cw_ascii_ieq(const char* a, const char* b) {
  unsigned char ca, cb;
  while (*a && *b) {
    ca = (unsigned char)*a++;
    cb = (unsigned char)*b++;
    if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
    if (ca != cb) return 0;
  }
  return (*a == '\0' && *b == '\0');
}

static int cw_try_add_ovl_candidate(char candidates[][260], int* count,
                                    int max_count, const char* path) {
  int i;
  if (!path || path[0] == '\0' || *count >= max_count) return 0;
  for (i = 0; i < *count; ++i) {
    if (cw_ascii_ieq(candidates[i], path)) return 0;
  }
  snprintf(candidates[*count], 260, "%s", path);
  (*count)++;
  return 1;
}

static void* gtool_ovl_resolve(void* mod, const char* upper_name,
                               const char* mixed_name, const char* plain_name) {
  void* p = GetProcAddress(mod, upper_name);
  if (!p && mixed_name) {
    p = GetProcAddress(mod, mixed_name);
  }
  if (!p && plain_name) {
    p = GetProcAddress(mod, plain_name);
  }
  return p;
}
#else /* _WIN32 */
static HMODULE g_g2ovl_handle = NULL;

static void* gtool_ovl_resolve(HMODULE mod, const char* upper_name,
                               const char* mixed_name, const char* plain_name) {
  FARPROC p = NULL;
  void* out = NULL;
  if (mixed_name) {
    p = GetProcAddress(mod, mixed_name);
  }
  if (!p && plain_name) {
    p = GetProcAddress(mod, plain_name);
  }
  if (!p && upper_name) {
    p = GetProcAddress(mod, upper_name);
  }
  memcpy(&out, &p, sizeof(out));
  return out;
}
#endif

int gtool_glide_load(char* source_out, size_t source_sz,
                     char* err_out, size_t err_sz) {
  const char* loaded_from = NULL;
#if defined(__DOS__) || defined(__MSDOS__)
  static const char* const kFallbacks[] = {
    "Z:\\GLIDE2X.OVL",
    "Z:\\SYSTEM\\GLIDE2X.OVL",
    "C:\\WINDOWS\\SYSTEM\\GLIDE2X.OVL",
    NULL
  };
  char candidates[36][260];
  int num_candidates = 0;
  const char* path_env;
  int i;

  /* 1. Current working directory first (standard 3dfx DOS OVL precedence) */
  cw_try_add_ovl_candidate(candidates, &num_candidates, 36, "GLIDE2X.OVL");

  /* 2. Directories in DOS PATH environment variable */
  path_env = getenv("PATH");
  if (path_env && path_env[0] != '\0') {
    const char* p = path_env;
    while (*p != '\0' && num_candidates < 32) {
      const char* sep = strchr(p, ';');
      size_t len = sep ? (size_t)(sep - p) : strlen(p);
      while (len > 0 && (p[0] == ' ' || p[0] == '\t')) {
        ++p;
        --len;
      }
      while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t')) {
        --len;
      }
      if (len > 0 && len < 240) {
        char buf[260];
        size_t dir_len = len;
        if (len == 1 && (p[0] == '\\' || p[0] == '/')) {
          cw_try_add_ovl_candidate(candidates, &num_candidates, 36,
                                   "\\GLIDE2X.OVL");
        } else {
          while (dir_len > 0 &&
                 (p[dir_len - 1] == '\\' || p[dir_len - 1] == '/')) {
            /* Preserve bare drive root like "Z:\" as "Z:" before adding "\" */
            if (dir_len == 3 && p[1] == ':') {
              --dir_len;
              break;
            }
            --dir_len;
          }
          if (dir_len > 0 && !(dir_len == 1 && p[0] == '.')) {
            memcpy(buf, p, dir_len);
            buf[dir_len] = '\0';
            snprintf(buf + dir_len, sizeof(buf) - dir_len, "\\GLIDE2X.OVL");
            cw_try_add_ovl_candidate(candidates, &num_candidates, 36, buf);
          }
        }
      }
      if (!sep) break;
      p = sep + 1;
    }
  }

  /* 3. Standard DOSBox / Win9x fallbacks if not already covered by PATH */
  for (i = 0; kFallbacks[i] != NULL; ++i) {
    cw_try_add_ovl_candidate(candidates, &num_candidates, 36, kFallbacks[i]);
  }

  g_g2ovl_loaded_path[0] = '\0';
  for (i = 0; i < num_candidates; ++i) {
    g_g2ovl_handle =
        cw_safe_load_ovl(candidates[i], &g_g2ovl_sel, &g_g2ovl_used_cwdll);
    if (g_g2ovl_handle != NULL) {
      snprintf(g_g2ovl_loaded_path, sizeof(g_g2ovl_loaded_path), "%s",
               candidates[i]);
      loaded_from = g_g2ovl_loaded_path;
      break;
    }
  }
  if (!g_g2ovl_handle) {
    if (err_out && err_sz > 0) {
      snprintf(err_out, err_sz,
               "Failed to load GLIDE2X.OVL (tried current dir, PATH, and Z:\\GLIDE2X.OVL)");
    }
    return 0;
  }
#else
  g_g2ovl_handle = LoadLibraryA("glide2x.dll");
  loaded_from = "glide2x.dll";
  if (!g_g2ovl_handle) {
    if (err_out && err_sz > 0) {
      snprintf(err_out, err_sz, "Failed to load glide2x.dll");
    }
    return 0;
  }
#endif

  if (source_out && source_sz > 0) {
    snprintf(source_out, source_sz, "%s", loaded_from);
  }

#define GLIDE2_RESOLVE_REQ_(ret, name, u, m, params)                                    \
  do {                                                                                  \
    void* _sym = gtool_ovl_resolve(g_g2ovl_handle, u, m, #name);                        \
    if (!_sym) {                                                                        \
      if (err_out && err_sz > 0) {                                                      \
        snprintf(err_out, err_sz, "Missing required symbol %s in %s", #name,            \
                 loaded_from);                                                          \
      }                                                                                 \
      gtool_glide_unload();                                                             \
      return 0;                                                                         \
    }                                                                                   \
    memcpy(&g_g2ovl_##name, &_sym, sizeof(g_g2ovl_##name));                             \
  } while (0);

#define GLIDE2_RESOLVE_OPT_(ret, name, u, m, params)                                    \
  do {                                                                                  \
    void* _sym = gtool_ovl_resolve(g_g2ovl_handle, u, m, #name);                        \
    if (_sym) {                                                                         \
      memcpy(&g_g2ovl_##name, &_sym, sizeof(g_g2ovl_##name));                           \
    } else {                                                                            \
      g_g2ovl_##name = NULL;                                                            \
    }                                                                                   \
  } while (0);

  GLIDE2_OVL_REQUIRED_FUNCS_X(GLIDE2_RESOLVE_REQ_)
  GLIDE2_OVL_OPTIONAL_FUNCS_X(GLIDE2_RESOLVE_OPT_)
#undef GLIDE2_RESOLVE_REQ_
#undef GLIDE2_RESOLVE_OPT_

  return 1;
}

void gtool_glide_unload(void) {
  if (g_g2ovl_handle) {
#if defined(__DOS__) || defined(__MSDOS__)
    if (g_g2ovl_used_cwdll) {
      FreeLibrary(g_g2ovl_handle);
      g_g2ovl_used_cwdll = 0;
    } else {
      cw_safe_free_ovl(g_g2ovl_sel);
      g_g2ovl_sel = 0;
    }
#else
    FreeLibrary(g_g2ovl_handle);
#endif
    g_g2ovl_handle = NULL;
  }
}

const char* gtool_glide2_try_get_string(FxU32 pname) {
  if (g_g2ovl_grGetString) {
    return g_g2ovl_grGetString(pname);
  }
  return NULL;
}

int gtool_try_get_proc_address(const char* proc_name) {
  char buf[64];
  if (!g_g2ovl_grGetProcAddress) {
    return -1;
  }
  if (!proc_name || proc_name[0] == '\0') {
    return 0;
  }
  snprintf(buf, sizeof(buf), "%s", proc_name);
  return (g_g2ovl_grGetProcAddress(buf) != NULL) ? 1 : 0;
}

int gtool_probe_symbol(const char* upper_sym, const char* mixed_sym,
                       const char* plain_sym) {
  if (!g_g2ovl_handle) {
    return 0;
  }
  return gtool_ovl_resolve(g_g2ovl_handle, upper_sym, mixed_sym, plain_sym) != NULL ? 1 : 0;
}

#endif /* GLIDE_TOOL_LOADER_IMPLEMENTATION */

#else /* Linux / POSIX / Win32-Glide3 direct linking */

static inline int gtool_glide_load(char* source_out, size_t source_sz,
                                   char* err_out, size_t err_sz) {
  (void)err_out;
  (void)err_sz;
  if (source_out && source_sz > 0) {
#if defined(_WIN32)
#  if GLIDE_VERSION == 3
    snprintf(source_out, source_sz, "glide3x.dll");
#  else
    snprintf(source_out, source_sz, "glide2x.dll");
#  endif
#elif GLIDE_VERSION == 3
    snprintf(source_out, source_sz, "libglide3x.so");
#else
    snprintf(source_out, source_sz, "libglide2x.so");
#endif
  }
  return 1;
}

static inline void gtool_glide_unload(void) {}

#define G2_HAS_OPTIONAL_FUNC(name) 1

#if GLIDE_VERSION == 2
static inline const char* gtool_glide2_try_get_string(FxU32 pname) {
  typedef const char* (FX_CALL *pfn_get_str)(FxU32);
  pfn_get_str fn = NULL;
  void* sym = dlsym(RTLD_DEFAULT, "grGetString");
  if (!sym) return NULL;
  memcpy(&fn, &sym, sizeof(fn));
  return fn ? fn(pname) : NULL;
}

static inline int gtool_try_get_proc_address(const char* proc_name) {
  typedef void (FX_CALL *gtool_any_proc_fn)(void);
  typedef gtool_any_proc_fn (FX_CALL *pfn_get_proc)(char*);
  pfn_get_proc fn = NULL;
  void* sym = dlsym(RTLD_DEFAULT, "grGetProcAddress");
  char buf[64];
  if (!sym) return -1;
  if (!proc_name || proc_name[0] == '\0') return 0;
  memcpy(&fn, &sym, sizeof(fn));
  if (!fn) return -1;
  snprintf(buf, sizeof(buf), "%s", proc_name);
  return (fn(buf) != NULL) ? 1 : 0;
}
#else
static inline int gtool_try_get_proc_address(const char* proc_name) {
  char buf[64];
  if (!proc_name || proc_name[0] == '\0') return 0;
  snprintf(buf, sizeof(buf), "%s", proc_name);
  return (grGetProcAddress(buf) != NULL) ? 1 : 0;
}
#endif

static inline int gtool_probe_symbol(const char* upper_sym, const char* mixed_sym,
                                     const char* plain_sym) {
#if defined(_WIN32)
  HMODULE mod = GetModuleHandleA("glide3x.dll");
  if (!mod) return 0;
  if (mixed_sym && GetProcAddress(mod, mixed_sym) != NULL) return 1;
  if (plain_sym && GetProcAddress(mod, plain_sym) != NULL) return 1;
  if (upper_sym && GetProcAddress(mod, upper_sym) != NULL) return 1;
  return 0;
#else
  (void)upper_sym;
  (void)mixed_sym;
  if (!plain_sym || plain_sym[0] == '\0') return 0;
  return (dlsym(RTLD_DEFAULT, plain_sym) != NULL) ? 1 : 0;
#endif
}

#endif /* DOS / Win32 vs Linux */

#endif /* GLIDE2_DOS_OVL_H */
