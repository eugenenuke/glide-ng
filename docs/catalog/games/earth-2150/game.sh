# Earth 2150: Escape from the Blue Planet (2000, Reality Pump / TopWare / SSI)
# Retail 2-CD + Official Patch v2.8.7.1 (Glide 3.x -> glide3x.dll)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Earth 2150"
WIN_GAME_DIR="Games/Earth2150"

# CD1 holds data1.cab (extracted unattended in post_install); CD2 is the play/movie/music disc.
CDIMG="${GAME_MEDIA_DIR}/Earth 2150 Escape from the Blue Planet cd2.ccd"
CD_METHOD="cdemu"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

DEFAULT_GAMESCOPE=""

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKLM\Software\Topware\Earth 2150|Language|REG_SZ|ENGLISH'
  'HKLM\Software\Topware\Earth 2150|Version|REG_SZ|1.0'
  'HKLM\Software\Topware\Earth 2150\BaseGame|Version|REG_SZ|2.3'
  'HKLM\Software\Topware\Earth 2150\BaseGame|Guid|REG_SZ|{9CAEEA89-0174-4aac-9544-9EBF76CCAB8E}'
  'HKLM\Software\Topware\Earth 2150\BaseGame\FileSystem|OutputDir|REG_SZ|C:\Games\Earth2150'
  'HKLM\Software\Topware\Earth 2150\BaseGame\FileSystem|DataPath|REG_SZ|C:\Games\Earth2150/>;D:\Game/>'
  'HKLM\Software\Topware\Earth 2150\BaseGame\Sound|SoundType|REG_DWORD|2'
  'HKLM\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Glide|REG_DWORD|1'
  'HKLM\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|OpenGL|REG_DWORD|1'
  'HKLM\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Direct3D|REG_DWORD|1'
  'HKLM\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Hardware|REG_DWORD|1'
  'HKLM\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Software|REG_DWORD|0'
  'HKCU\Software\Topware\Earth 2150|Language|REG_SZ|ENGLISH'
  'HKCU\Software\Topware\Earth 2150\BaseGame\FileSystem|OutputDir|REG_SZ|C:\Games\Earth2150'
  'HKCU\Software\Topware\Earth 2150\BaseGame\FileSystem|DataPath|REG_SZ|C:\Games\Earth2150/>;D:\Game/>'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Glide|REG_DWORD|1'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|OpenGL|REG_DWORD|1'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Direct3D|REG_DWORD|1'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Hardware|REG_DWORD|1'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Enumeration|Software|REG_DWORD|0'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Default|Renderer|REG_SZ|Glide 0'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Default|RendererType|REG_DWORD|2'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Default|Width|REG_DWORD|1280'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Default|Height|REG_DWORD|1024'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Default|BitDepth|REG_DWORD|16'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Default|FullScreen|REG_DWORD|1'
  'HKCU\Software\Topware\Earth 2150\BaseGame\Intro|ShowOnStart|REG_DWORD|0'
)

INST_CMD=()
PATCH_CMD=()
CONF_CMD=("Setup.exe")
RUN_CMD=("Earth2150.exe")

# Glide resolution & native comparison variants (--variant=NAME)
RUN_CMD_1024=("Earth2150.exe")
RUN_CMD_1280=("Earth2150.exe")
RUN_CMD_1600=("Earth2150.exe")

RUN_CMD_d3d=("Earth2150.exe")
RUN_WRAPPER_d3d="native"

RUN_CMD_opengl=("Earth2150.exe")
RUN_WRAPPER_opengl="native"

pre_run() {
  local rtype="2" rname="Glide 0" bpp="16" w="" h=""
  case "${ACTIVE_VARIANT:-}" in
    1024)   w="1024"; h="768" ;;
    1280)   w="1280"; h="1024" ;;
    1600)   w="1600"; h="1200" ;;
    d3d)    rtype="0"; rname="display Direct3D HAL"; bpp="16" ;;
    opengl) rtype="1"; rname='\\.\DISPLAY1 OpenGL Hardware'; bpp="32" ;;
  esac
  local key='HKCU\Software\Topware\Earth 2150\BaseGame\Graphics\Default'
  local wenv=(env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"})
  "${wenv[@]}" "$RUNNER_WINE" reg add "$key" /v RendererType /t REG_DWORD /d "$rtype" /f >/dev/null 2>&1 || true
  "${wenv[@]}" "$RUNNER_WINE" reg add "$key" /v Renderer /t REG_SZ /d "$rname" /f >/dev/null 2>&1 || true
  "${wenv[@]}" "$RUNNER_WINE" reg add "$key" /v BitDepth /t REG_DWORD /d "$bpp" /f >/dev/null 2>&1 || true
  if [[ -n "$w" && -n "$h" ]]; then
    "${wenv[@]}" "$RUNNER_WINE" reg add "$key" /v Width /t REG_DWORD /d "$w" /f >/dev/null 2>&1 || true
    "${wenv[@]}" "$RUNNER_WINE" reg add "$key" /v Height /t REG_DWORD /d "$h" /f >/dev/null 2>&1 || true
  fi
}

post_install() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local iso="${GAME_MEDIA_DIR}/Earth 2150 Escape from the Blue Planet cd1.iso"
  local stage="${WINE_PREFIX}/.earth2150_cd_stage"

  rm -rf -- "$stage"
  mkdir -p "$root" "$stage/cab" "$stage/out"
  chmod -R u+w -- "$root" 2>/dev/null || true

  echo "[glide-wine] Extracting Earth 2150 CD1 InstallShield payload (unshield)..." >&2
  extract_iso "$iso" "$stage/cab" data1.cab data1.hdr
  unshield -d "$stage/out" x "$stage/cab/data1.cab" >/dev/null

  if [[ -d "$stage/out/program" ]]; then
    merge_tree_ci "$stage/out/program" "$root"
  fi
  if [[ -f "$stage/out/Regular exe/EARTH2150.EXE" ]]; then
    cp -f "$stage/out/Regular exe/EARTH2150.EXE" "${root}/Earth2150.exe"
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$root"
  strip_glide_dlls "$root"
}

post_patch() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local rar="${PATCH_DIR}/Earth_2150_Patch_2871.rar"
  local stage="${WINE_PREFIX}/.earth2150_patch_stage"

  if [[ -f "$rar" && -d "$root" ]]; then
    rm -rf -- "$stage"
    mkdir -p "$stage"
    extract_patch "$rar" "${stage}/rar"
    local upd_exe
    upd_exe="$(find "${stage}/rar" -iname "earth2150update_eng.exe" | head -n 1)"
    if [[ -n "$upd_exe" && -f "$upd_exe" ]]; then
      echo "[glide-wine] Extracting Earth 2150 Patch 2871 into ${root}..." >&2
      7z x -y -o"${stage}/upd" "$upd_exe" >/dev/null
      if [[ -f "${stage}/upd/Earth2150.exe" ]]; then
        cp -f "${stage}/upd/Earth2150.exe" "${root}/Earth2150.exe"
      fi
      if [[ -f "${stage}/upd/Update008.wd" ]]; then
        mkdir -p "${root}/WDFiles"
        cp -f "${stage}/upd/Update008.wd" "${root}/WDFiles/Update008.wd"
      fi
    fi
    rm -rf -- "$stage"
  fi

  strip_glide_dlls "$root"
}
