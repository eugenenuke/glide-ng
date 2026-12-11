# Hardwar: The Future Is Greedy (1998, The Software Refinery / Gremlin Interactive)
# Retail UK CD1 + Official Patch v2.04 (Glide 3.x / 2.x -> glide3x.dll / glide2x.dll)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Hardwar. The Future Is Greedy"
WIN_GAME_DIR="Program Files (x86)/Hardwar"

CDIMG="${GAME_MEDIA_DIR}/HARD_UK1.cue"
CD_METHOD="cdemu"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

DEFAULT_GAMESCOPE=""

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKCU\Software\Refinery\Hardman\Config|Installed|REG_SZ|V2'
  'HKCU\Software\Refinery\Hardman\Config|Version|REG_SZ|U2.04'
  'HKCU\Software\Refinery\Hardman\Config|RunPath|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKCU\Software\Refinery\Hardman\Config|SourcePath|REG_SZ|D:\'
  'HKCU\Software\Refinery\Hardman\Config|SavePath|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKCU\Software\Refinery\Hardman\Config|DataPath|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKCU\Software\Refinery\Hardman\Config|DataPath2|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKCU\Software\Refinery\Hardman\Config|GDVPath|REG_SZ|D:\'
  'HKCU\Software\Refinery\Hardman\Config|GDVPath2|REG_SZ|D:\'
  'HKCU\Software\Refinery\Hardman\Config|GDVPath3|REG_SZ|D:\'
  'HKCU\Software\Refinery\Hardman\Config|GDVPath4|REG_SZ|D:\'
  'HKLM\Software\Refinery\Hardman\Config|Installed|REG_SZ|V2'
  'HKLM\Software\Refinery\Hardman\Config|Version|REG_SZ|U2.04'
  'HKLM\Software\Refinery\Hardman\Config|RunPath|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKLM\Software\Refinery\Hardman\Config|SourcePath|REG_SZ|D:\'
  'HKLM\Software\Refinery\Hardman\Config|SavePath|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKLM\Software\Refinery\Hardman\Config|DataPath|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKLM\Software\Refinery\Hardman\Config|DataPath2|REG_SZ|C:\Program Files (x86)\Hardwar\'
  'HKLM\Software\Refinery\Hardman\Config|GDVPath|REG_SZ|D:\'
)

INST_CMD=()
PATCH_CMD=()
CONF_CMD=("Hardman.exe")
RUN_CMD=("Hardman.exe")

# Renderer variants (--variant=NAME; updates 3DMode in HKCU\Software\Refinery\Hardman\Config)
RUN_CMD_glide3=("Hardman.exe")
RUN_CMD_glide2=("Hardman.exe")

RUN_CMD_d3d=("Hardman.exe")
RUN_WRAPPER_d3d="native"

RUN_CMD_soft=("Hardman.exe")
RUN_WRAPPER_soft="native"

pre_run() {
  local mode="2"
  case "${ACTIVE_VARIANT:-}" in
    soft)   mode="0" ;;
    glide2) mode="1" ;;
    glide3) mode="2" ;;
    d3d)    mode="3" ;;
  esac
  env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
    "$RUNNER_WINE" reg add 'HKCU\Software\Refinery\Hardman\Config' /v 3DMode /t REG_DWORD /d "$mode" /f >/dev/null 2>&1 || true
}

post_install() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/HARD_UK1.bin"
  local stage="${WINE_PREFIX}/.hardwar_cd_stage"

  rm -rf -- "$stage"
  mkdir -p "$root" "$stage"
  chmod -R u+w -- "$root" 2>/dev/null || true

  echo "[glide-wine] Extracting Hardwar CD1 payload from ${img##*/}..." >&2
  extract_iso "$img" "$stage" Hardwar.res HardwarW.exe Hardman.exe Media.txt VFX.DLL MFC42.DLL MSVCRT.DLL Readme.txt dsetup.dll dsetup32.dll
  merge_tree_ci "$stage" "$root"

  rm -rf -- "$stage"
  rm -f -- "${root}/.patch_204_applied"
  chmod -R u+w -- "$root"
  strip_glide_dlls "$root"
}

post_patch() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local rar204="${PATCH_DIR}/Hardwar_204_Patch.rar"
  local stage="${WINE_PREFIX}/.hardwar_patch_stage"

  if [[ -f "$rar204" && ( ! -f "${root}/.patch_204_applied" || ! -s "${root}/HardwarW.exe" ) ]]; then
    rm -rf -- "$stage"
    mkdir -p "$stage" "$root"
    extract_patch "$rar204" "${stage}/rar"
    local exe204
    exe204="$(find "${stage}/rar" -iname "hardwaru204.exe" | head -n 1)"
    if [[ -n "$exe204" && -f "$exe204" ]]; then
      echo "[glide-wine] Extracting Hardwar v2.04 CAB payload into ${root}..." >&2
      7z x -y -o"${stage}/cab" "$exe204" >/dev/null
      merge_tree_ci "${stage}/cab" "$root"
      touch "${root}/.patch_204_applied"
    fi
    rm -rf -- "$stage"
  fi

  strip_glide_dlls "$root"
}
