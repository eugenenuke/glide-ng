# Frogger (1997, Millennium Interactive / Hasbro Interactive)
# Retail CD v3.0e (Glide 2.x -> FROGGER.EXE -> MRGLD16R.DLL -> glide2x.dll)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Frogger"
WIN_GAME_DIR="Games/Frogger"

# Mixed-mode Alcohol 120% MDS/MDF (data + Redbook CD-Audio, loaded via CDEmu).
CDIMG="${GAME_MEDIA_DIR}/FROGGER.mds"
CD_METHOD="cdemu"

DEFAULT_WRAPPER="gng"
DEFAULT_RUNNER="system"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKLM\Software\Hasbro Interactive\Frogger|InstalledPath|REG_SZ|C:\Games\Frogger'
  'HKLM\Software\Hasbro Interactive\Frogger|Version|REG_SZ|v3.0e'
  'HKLM\Software\Hasbro Interactive\Frogger|Valid|REG_DWORD|1'
  'HKLM\Software\Hasbro Interactive\Frogger|Radio|REG_DWORD|3'
  'HKLM\Software\SCEE\Cambridge\GAMES|Frogger|REG_SZ|SOFTWARE\Hasbro Interactive\Frogger'
)

INST_CMD=()
PATCH_CMD=()
CONF_CMD=("C:\\windows\\VideoSetup.exe")
RUN_CMD=("FROGGER.EXE")

# Direct3D comparison variant (MRd3d16R.dll / MRD3DSetupRenderer, 640x480)
RUN_CMD_d3d=("FROGGER.EXE")
RUN_WRAPPER_d3d="native"

# 192-byte MR_RENDERER_CORE structs (640x480x16):
# - Glide: MRgld16R.dll / MRGlideSetupRenderer
# - D3D:   MRd3d16R.dll / MRD3DSetupRenderer (Direct3D HAL)
_MR_CORE_GLIDE="05000100c000000002000000fbdf01000040010000c601003200000080020000e001000010000000000000004d52676c643136522e646c6c000000004d52476c696465536574757052656e64657265720000000000000000000000003344667820556e6b6e6f776e20566f6f646f6f2028476c69646520322e3536290000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
_MR_CORE_D3D="05000100c000000001000000fbdf01000040010000c601003200000080020000e001000010000000000000004d526433643136522e646c6c000000004d52443344536574757052656e6465726572000000000000000000000000000044697265637433442048414c00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"

pre_run() {
  local reg_key='HKLM\Software\Wow6432Node\Hasbro Interactive\Frogger'
  local blob="${_MR_CORE_GLIDE}"
  if [[ "${ACTIVE_VARIANT:-}" == "d3d" ]]; then
    blob="${_MR_CORE_D3D}"
  fi
  WINEPREFIX="${WINE_PREFIX}" "${WINE_BIN}" reg add "${reg_key}" /v MR_RENDERER_CORE /t REG_BINARY /d "${blob}" /f >/dev/null 2>&1 || true
  WINEPREFIX="${WINE_PREFIX}" "${WINE_BIN}" reg add "${reg_key}" /v Valid /t REG_DWORD /d 1 /f >/dev/null 2>&1 || true
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local diag="${REPO_ROOT}/scripts/dos_diag.py"
  mkdir -p "${dest}"
  if [[ ! -f "${dest}/FROGGER.EXE" ]]; then
    echo "[glide-wine] Extracting Frogger CD payload to ${dest}..." >&2
    local tmp
    tmp="$(mktemp -d)"
    python3 "${diag}" disc extract "${CDIMG}" FROGGER --out "${tmp}" >/dev/null
    python3 "${diag}" disc extract "${CDIMG}" DLLS --out "${tmp}" >/dev/null
    python3 "${diag}" disc extract "${CDIMG}" ESCAPE --out "${tmp}" >/dev/null
    cp -a "${tmp}/FROGGER/." "${dest}/"
    cp -a "${tmp}/DLLS/." "${dest}/"
    cp -a "${tmp}/ESCAPE/." "${dest}/"
    cp -f "${dest}/VIDSETUP.EXE" "${WINE_PREFIX}/drive_c/windows/VideoSetup.exe"
    cp -f "${dest}/MRGLD16R.DLL" "${dest}/MRD3D16R.DLL" "${dest}/MRD3D08R.DLL" \
      "${WINE_PREFIX}/drive_c/windows/syswow64/" 2>/dev/null || true
    rm -rf "${tmp}"
  fi
  chmod -R u+w "${dest}" 2>/dev/null || true
  strip_glide_dlls "${dest}"
}
