# Hitman: Codename 47 (2000, IO Interactive) - glide-wine configuration
# Retail CD InstallShield cabinet + Official SP1a (build 192) + No-CD build 192
# Note: h47_widescreen.7z (h1w.dll) only hooks RenderD3D / RenderOpenGL, not Render3DFX.dll.

GAME_MEDIA_DIR="${MEDIA_DIR}/Hitman 47"
WIN_GAME_DIR="Hitman"

# Single data track CD; No-CD build 192 removes SafeDisc so no disc image is needed at runtime.
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Native DirectMusic avoids wine-cachyos 10.0 dmsynth synth_sink_wait_play_end
# startup deadlock and preserves Jesper Kyd's dynamic .sgt/.dls soundtrack.
WINETRICKS_VERBS=("directmusic")

# Gamescope scales 1024x768 Glide output cleanly to fullscreen and confines cursor.
DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear")

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKLM\Software\IO Interactive\Hitman - Codename 47|SetupLang|REG_DWORD|1'
  'HKLM\Software\IO Interactive\Hitman - Codename 47|InstallPath|REG_SZ|C:\Hitman'
)

INST_CMD=()
CONF_CMD=("Setup.exe")
PATCH_CMD=()
RUN_CMD=("Hitman.exe")

# Alternate audio / renderer baselines (--variant=NAME)
RUN_CMD_dsoal=("Hitman.exe")
RUN_DLL_dsoal=("dsound=n,b")

RUN_CMD_d3d=("Hitman.exe")
RUN_WRAPPER_d3d="native"
RUN_DLL_d3d=("ddraw=b")

RUN_CMD_opengl=("Hitman.exe")
RUN_WRAPPER_opengl="native"

_hitman_find_file_ci() {
  local dir="$1" target="$2" f base
  local nullglob_was_set=0
  shopt -q nullglob && nullglob_was_set=1
  shopt -s nullglob
  for f in "${dir}"/*; do
    [[ -f "$f" ]] || continue
    base="${f##*/}"
    if [[ "${base,,}" == "${target,,}" ]]; then
      (( ! nullglob_was_set )) && shopt -u nullglob
      printf '%s\n' "$f"
      return 0
    fi
  done
  (( ! nullglob_was_set )) && shopt -u nullglob
  return 1
}

_hitman_write_ini() {
  local ini_path="$1" draw_dll="$2" default_res="${3:-1024x768}"
  local res="$default_res" existing line
  if existing="$(_hitman_find_file_ci "${ini_path%/*}" "Hitman.ini" 2>/dev/null)" && [[ -f "$existing" ]]; then
    while IFS= read -r line || [[ -n "$line" ]]; do
      line="${line%$'\r'}"
      if [[ "${line,,}" =~ ^[[:space:]]*resolution[[:space:]]+([^[:space:]]+) ]]; then
        res="${BASH_REMATCH[1]}"
        break
      fi
    done < "$existing"
    [[ "$existing" != "$ini_path" ]] && rm -f -- "$existing"
  fi

  write_crlf_file "$ini_path" <<EOF
Include Setup\\Locale.zip
DrawDll ${draw_dll}
SoundDll Sound.dll
ScriptDll GSC.dll
LocaleDLL Locale.dll
Resolution ${res}
DisablePAL
EOF
}

_hitman_set_draw_dll() {
  local ini_path="$1" draw_dll="$2"
  local existing line replaced=0 out=()
  if existing="$(_hitman_find_file_ci "${ini_path%/*}" "Hitman.ini" 2>/dev/null)" && [[ -f "$existing" ]]; then
    while IFS= read -r line || [[ -n "$line" ]]; do
      line="${line%$'\r'}"
      if [[ "${line,,}" =~ ^[[:space:]]*drawdll[[:space:]] ]]; then
        if (( ! replaced )); then
          out+=("DrawDll ${draw_dll}")
          replaced=1
        fi
      else
        out+=("$line")
      fi
    done < "$existing"
    (( ! replaced )) && out+=("DrawDll ${draw_dll}")
    [[ "$existing" != "$ini_path" ]] && rm -f -- "$existing"
    write_crlf_file "$ini_path" < <(printf '%s\n' "${out[@]}")
  else
    _hitman_write_ini "$ini_path" "$draw_dll" "1024x768"
  fi
}

pre_run() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || return 0
  local draw_dll="Render3DFX.dll"
  case "${ACTIVE_VARIANT:-}" in
    d3d)    draw_dll="RenderD3D.dll" ;;
    opengl) draw_dll="RenderOpenGL.dll" ;;
  esac
  _hitman_set_draw_dll "${dest}/Hitman.ini" "$draw_dll"
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/Hitman - Codename 47.bin"
  local stage="${WINE_PREFIX}/.h47_cd_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting Hitman: Codename 47 InstallShield payload from ${img##*/}..." >&2
  extract_iso "$img" "$stage" data1.cab data1.hdr Hitman.Exe Hitman.ini
  extract_installshield "${stage}/data1.cab" "$dest" "Engine files" "Game files" "Game Setup files"

  local src_exe="" src_ini=""
  src_exe="$(_hitman_find_file_ci "$stage" "Hitman.Exe" || true)"
  if [[ -z "$src_exe" ]]; then
    echo "Error: Hitman.Exe missing from ${img##*/}." >&2
    rm -rf -- "$stage"
    return 1
  fi
  rm -f -- "${dest}/Hitman.Exe" "${dest}/hitman.exe" "${dest}/HITMAN.EXE"
  cp -f -- "$src_exe" "${dest}/Hitman.exe"

  src_ini="$(_hitman_find_file_ci "$stage" "Hitman.ini" || true)"
  if [[ -n "$src_ini" ]]; then
    rm -f -- "${dest}/Hitman.ini" "${dest}/hitman.ini"
    cp -f -- "$src_ini" "${dest}/Hitman.ini"
  fi

  local locale_en=""
  locale_en="$(_hitman_find_file_ci "${dest}/Setup/Locale" "language-English.zip" || true)"
  if [[ -n "$locale_en" ]]; then
    cp -f -- "$locale_en" "${dest}/Setup/Locale.zip"
  else
    echo "Warning: Setup/Locale/language-English.zip missing; Hitman may fail on Locale.zip." >&2
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local sp1_rar="${PATCH_DIR}/Hitman_Codename_47_SP1_b192.rar"
  local dsoal_arc="${PATCH_DIR}/DSOAL.7z"
  local stage="${WINE_PREFIX}/.h47_patch_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  if [[ -f "$sp1_rar" ]]; then
    extract_patch "$sp1_rar" "${stage}/sp1"

    if [[ ! -f "${dest}/.sp1_b192_applied" ]]; then
      if [[ ! -f "${stage}/sp1/hitman_sp1a.exe" ]]; then
        echo "Error: hitman_sp1a.exe missing inside ${sp1_rar##*/}." >&2
        rm -rf -- "$stage"
        return 1
      fi
      7z x -tzip -y "-o${dest}" "${stage}/sp1/hitman_sp1a.exe" >/dev/null
      echo "[glide-wine] Launching Hitman SP1a (b192) patcher (confirm C:\\Hitman if prompted)..." >&2
      (
        cd "$dest"
        env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
          "$RUNNER_WINE" HitmanSp1a.exe
      )
      rm -f -- "${dest}/HitmanSp1a.exe" "${dest}/HitmanSP1a.zip" "${dest}/msvcp60.dll"
      touch "${dest}/.sp1_b192_applied"
    fi

    if [[ -f "${stage}/sp1/fix/Hitman.Exe" ]]; then
      rm -f -- "${dest}/Hitman.Exe" "${dest}/hitman.exe" "${dest}/HITMAN.EXE"
      cp -f -- "${stage}/sp1/fix/Hitman.Exe" "${dest}/Hitman.exe"
    fi
    if [[ -f "${stage}/sp1/fix/System.dll" ]]; then
      rm -f -- "${dest}/system.dll" "${dest}/System.dll" "${dest}/SYSTEM.DLL"
      cp -f -- "${stage}/sp1/fix/System.dll" "${dest}/System.dll"
    fi
  else
    echo "Warning: SP1 patch archive not found: ${sp1_rar}" >&2
  fi

  _hitman_write_ini "${dest}/Hitman.ini" "Render3DFX.dll" "1024x768"

  # Stage optional Win32 DSOAL for DirectSound3D/EAX (inactive unless '--variant=dsoal').
  if [[ -f "$dsoal_arc" ]]; then
    extract_patch "$dsoal_arc" "${stage}/dsoal"
    local f
    for f in dsound.dll dsoal-aldrv.dll alsoft.ini; do
      if [[ -f "${stage}/dsoal/DSOAL/Win32/${f}" ]]; then
        cp -f -- "${stage}/dsoal/DSOAL/Win32/${f}" "${dest}/${f}"
      fi
    done
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}
