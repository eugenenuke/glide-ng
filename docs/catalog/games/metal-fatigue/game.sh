# Metal Fatigue (2000, Zono / Psygnosis / TalonSoft — GOG v1.04 Hotfix)
# DRM-free GOG release (Glide 2.x -> GlideRendEng.dll -> glide2x.dll)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Metal Fatigue"
GOG_INSTALLER="${GAME_MEDIA_DIR}/gog/setup_metal_fatigue_1.04_hotfix_(21665).exe"
WIN_GAME_DIR="Games/MetalFatigue"

DEFAULT_GAMESCOPE="1280x1024"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\SOFTWARE\Psygnosis\Metal Fatigue|path|REG_SZ|C:\Games\MetalFatigue'
  'HKLM\SOFTWARE\Psygnosis\Metal Fatigue|cdpath|REG_SZ|C:\Games\MetalFatigue\'
  'HKLM\SOFTWARE\Psygnosis\Metal Fatigue|Driver|REG_DWORD|1'
  'HKLM\SOFTWARE\Psygnosis\Metal Fatigue|Resolution|REG_DWORD|4'
)

INST_CMD=()
PATCH_CMD=()
BINARY_PATCHES=("metal-fatigue/ram-check-fix" "metal-fatigue/opengl-ext-fix")
CONF_CMD=("HardwareDetect.exe")
RUN_CMD=("MFatigue.exe")

# Glide resolution & native comparison variants (--variant=NAME)
RUN_CMD_640=("MFatigue.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("MFatigue.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_960=("MFatigue.exe")
RUN_GAMESCOPE_960="960x720"

RUN_CMD_1024=("MFatigue.exe")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_1280=("MFatigue.exe")
RUN_GAMESCOPE_1280="1280x1024"

RUN_CMD_1600=("MFatigue.exe")
RUN_GAMESCOPE_1600="1600x1200"

RUN_CMD_d3d=("MFatigue.exe")
RUN_WRAPPER_d3d="native"

RUN_CMD_opengl=("MFatigue.exe")
RUN_WRAPPER_opengl="native"

pre_run() {
  local drv="1" res="4"
  case "${ACTIVE_VARIANT:-}" in
    640)    res="0" ;;
    800)    res="1" ;;
    960)    res="2" ;;
    1024)   res="3" ;;
    1280)   res="4" ;;
    1600)   res="5" ;;
    d3d)    drv="2" ;;
    opengl) drv="3" ;;
  esac
  local wenv=(env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"})
  "${wenv[@]}" "$RUNNER_WINE" reg add 'HKLM\SOFTWARE\Psygnosis\Metal Fatigue' /v Driver /t REG_DWORD /d "$drv" /f /reg:32 >/dev/null 2>&1 || true
  "${wenv[@]}" "$RUNNER_WINE" reg add 'HKLM\SOFTWARE\Psygnosis\Metal Fatigue' /v Driver /t REG_DWORD /d "$drv" /f >/dev/null 2>&1 || true
  "${wenv[@]}" "$RUNNER_WINE" reg add 'HKLM\SOFTWARE\Psygnosis\Metal Fatigue' /v Resolution /t REG_DWORD /d "$res" /f /reg:32 >/dev/null 2>&1 || true
  "${wenv[@]}" "$RUNNER_WINE" reg add 'HKLM\SOFTWARE\Psygnosis\Metal Fatigue' /v Resolution /t REG_DWORD /d "$res" /f >/dev/null 2>&1 || true
}

post_install() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"

  if [[ ! -f "$GOG_INSTALLER" ]]; then
    echo "[glide-wine] ERROR: GOG installer not found at: $GOG_INSTALLER" >&2
    return 1
  fi
  if ! command -v innoextract >/dev/null 2>&1; then
    echo "[glide-wine] ERROR: innoextract is required to unpack the GOG installer." >&2
    return 1
  fi

  echo "[glide-wine] Unpacking GOG Metal Fatigue v1.04 into ${root}..." >&2
  rm -rf -- "$root"
  mkdir -p "$root"
  innoextract -s -d "$root" "$GOG_INSTALLER"

  if [[ -d "${root}/app" ]]; then
    shopt -s dotglob nullglob
    mv "${root}/app/"* "$root/"
    shopt -u dotglob nullglob
    rmdir "${root}/app" 2>/dev/null || true
  fi
  rm -rf "${root}/tmp" "${root}/__redist" "${root}/commonappdata"

  # Enable optional Direct3D / OpenGL comparison renderers alongside Glide.
  [[ -f "${root}/_unsupported/DirectXRendEng.dll" ]] && cp -f "${root}/_unsupported/DirectXRendEng.dll" "${root}/DirectXRendEng.dll"
  [[ -f "${root}/_unsupported/OpenGLRendEng.dll" ]]  && cp -f "${root}/_unsupported/OpenGLRendEng.dll"  "${root}/OpenGLRendEng.dll"

  # Strip GOG-bundled nGlide DLLs so glide-ng's glide2x.dll on WINEPATH is loaded.
  rm -f "${root}/glide.dll" \
        "${root}/glide2x.dll" \
        "${root}/glide3x.dll" \
        "${root}/3DfxSpl.dll" \
        "${root}/3DfxSpl2.dll" \
        "${root}/3DfxSpl3.dll" \
        "${root}/nglide_config.exe" \
        "${root}/nGlideEULA.txt" \
        "${root}/nglide_readme.txt"
  strip_glide_dlls "$root"

  chmod -R u+w -- "$root"

  # Install Intel Indeo 5 codec (ir50_32.dll) for .avi cinematics without 16-bit winevdm.
  local iv5_cache="${HOME}/.cache/winetricks/icodecs"
  local iv5_exe="${iv5_cache}/iv5setup.exe"
  local iv5_sha="51bec25488b5b94eb3ce49b0a117618c9526161fd0753817a7a724ce25ff0cad"
  local iv5_url="https://download.civforum.de/civ2/iv5setup.exe"
  local sys_dir="${WINE_PREFIX}/drive_c/windows/syswow64"
  [[ -d "$sys_dir" ]] || sys_dir="${WINE_PREFIX}/drive_c/windows/system32"
  if [[ ! -f "${sys_dir}/ir50_32.dll" ]]; then
    if [[ ! -f "$iv5_exe" ]] && command -v curl >/dev/null 2>&1; then
      mkdir -p "$iv5_cache"
      echo "[glide-wine] Downloading Indeo 5 codec (iv5setup.exe)..." >&2
      curl -fsSL -o "${iv5_exe}.tmp" "$iv5_url" && mv -f "${iv5_exe}.tmp" "$iv5_exe" || rm -f "${iv5_exe}.tmp"
    fi
    if [[ -f "$iv5_exe" ]] && echo "${iv5_sha}  ${iv5_exe}" | sha256sum -c --status 2>/dev/null \
       && command -v cabextract >/dev/null 2>&1 && command -v unshield >/dev/null 2>&1; then
      local iv5_stage="${WINE_PREFIX}/.iv5_stage"
      rm -rf -- "$iv5_stage"
      mkdir -p "${iv5_stage}/cab" "${iv5_stage}/out"
      echo "[glide-wine] Extracting Indeo 5 (ir50_32.dll) into ${sys_dir}..." >&2
      cabextract -q -d "${iv5_stage}/cab" "$iv5_exe"
      unshield -d "${iv5_stage}/out" x "${iv5_stage}/cab/data1.cab" >/dev/null
      find "${iv5_stage}/out" -type f \( -iname "ir50_32.dll" -o -iname "ir50_qc.dll" -o -iname "ir50_qcx.dll" \) \
        -exec cp -f {} "${sys_dir}/" \;
      rm -rf -- "$iv5_stage"
    else
      echo "[glide-wine] WARN: Indeo 5 codec (iv5setup.exe) unavailable; .avi cinematics will be skipped." >&2
    fi
  fi

  # Populate exact "\n,2,-1" driver:* registry strings via HardwareDetect.exe.
  if [[ -f "${root}/HardwareDetect.exe" ]]; then
    echo "[glide-wine] Running HardwareDetect.exe to register Glide/DirectX/OpenGL drivers..." >&2
    local gng_wpath=""
    [[ -n "${GNG_WIN32_DIR:-}" ]] && gng_wpath="Z:${GNG_WIN32_DIR//\//\\}"
    (
      cd "$root"
      env "WINEPREFIX=${WINE_PREFIX}" \
          ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
          ${gng_wpath:+"WINEPATH=${gng_wpath}"} \
          WINEDLLOVERRIDES="glide2x=n" \
          "$RUNNER_WINE" HardwareDetect.exe >/dev/null 2>&1 || true
    )
  fi
}
