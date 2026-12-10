# Descent 3 (1999, Outrage Entertainment / Interplay) - glide-wine configuration
# Glide 2.x (MAIN.EXE -> glide2x.dll, 640x480 / 800x600 / 1024x768)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Descent III"
WIN_GAME_DIR="Games/Descent3"
RUN_CMD=("MAIN.EXE" "-launched" "-glide" "-Width" "1024" "-Height" "768")

DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
# 2-disc set: d3_cd1.mds (CD1), d3_cd2.mds (CD2)
CDIMG="${GAME_MEDIA_DIR}/d3_cd1.mds"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Retail InstallShield 5 Setup.exe forks _INS5576._MP asynchronously and hits
# -113/-117 copy errors under Wine; post_install() extracts data1.cab via
# unshield and copies CD1 missions/movies cleanly.
INST_CMD=()
CONF_CMD=("Descent 3.exe")
PATCH_CMD=("C:\\d3_patch\\d3_us_1.4_patch.exe")
SHELL_CMD=()

# === Registry & Winetricks ====================================================
# PreferredRenderer: 2 = OpenGL, 3 = Direct3D, 4 = Glide
# RS_resolution: 1 = 640x480, 2 = 800x600, 4 = 1024x768
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\SOFTWARE\Outrage\Descent3|PreferredRenderer|REG_DWORD|4'
  'HKLM\SOFTWARE\Outrage\Descent3|RS_resolution|REG_DWORD|4'
  'HKLM\SOFTWARE\Outrage\Descent3|InstallPath|REG_SZ|C:\Games\Descent3'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("MAIN.EXE" "-launched" "-glide" "-Width" "640" "-Height" "480")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("MAIN.EXE" "-launched" "-glide" "-Width" "800" "-Height" "600")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("MAIN.EXE" "-launched" "-glide" "-Width" "1024" "-Height" "768")
RUN_GAMESCOPE_1024="1024x768"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local res_idx=4
  case "${ACTIVE_VARIANT_TAG:-}" in
    640) res_idx=1 ;;
    800) res_idx=2 ;;
  esac
  WINEPREFIX="$WINE_PREFIX" "$WINE_BIN" reg add 'HKLM\SOFTWARE\Outrage\Descent3' \
    /v PreferredRenderer /t REG_DWORD /d 4 /f /reg:32 >/dev/null 2>&1 || true
  WINEPREFIX="$WINE_PREFIX" "$WINE_BIN" reg add 'HKLM\SOFTWARE\Outrage\Descent3' \
    /v RS_resolution /t REG_DWORD /d "$res_idx" /f /reg:32 >/dev/null 2>&1 || true
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -z "${CDDIR:-}" || ! -f "${CDDIR}/data1.cab" ]]; then
    echo "[glide-wine] Error: Descent 3 CD1 not mounted at CDDIR='${CDDIR:-}'" >&2
    return 1
  fi
  if ! command -v unshield >/dev/null 2>&1; then
    echo "[glide-wine] Error: 'unshield' is required to extract data1.cab" >&2
    return 1
  fi

  echo "[glide-wine] Extracting Descent 3 CD1 (data1.cab) into ${dest}..."
  local tmpdir
  tmpdir="$(mktemp -d)"
  unshield -d "$tmpdir" x "${CDDIR}/data1.cab" >/dev/null

  mkdir -p "$dest" "$dest/missions" "$dest/movies" "$dest/netgames" "$dest/demo" "$dest/custom"
  cp -r "${tmpdir}/Core_Files/." "$dest/"
  rm -rf "$tmpdir"

  echo "[glide-wine] Copying Descent 3 CD1 missions and movies..."
  if [[ -d "${CDDIR}/missions" ]]; then
    cp -r "${CDDIR}/missions/." "$dest/missions/"
  fi
  if [[ -d "${CDDIR}/movies" ]]; then
    cp -r "${CDDIR}/movies/." "$dest/movies/"
  fi

  chmod -R u+w "$dest"
  chmod u+rx "$dest"/*.exe "$dest"/*.EXE 2>/dev/null || true

  # Stage official US v1.4 patch if present
  local patch_rar="${PATCH_DIR}/Descent_3_14_patch.rar"
  local patch_stage="${WINE_PREFIX}/drive_c/d3_patch"
  if [[ -f "$patch_rar" ]] && command -v 7z >/dev/null 2>&1; then
    echo "[glide-wine] Staging US v1.4 patch into ${patch_stage}..."
    mkdir -p "$patch_stage"
    7z x -y -o"$patch_stage" "$patch_rar" >/dev/null
    chmod u+rx "$patch_stage/d3_us_1.4_patch.exe" 2>/dev/null || true
  fi
}
