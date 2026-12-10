# Nightmare Creatures (1997, Kalisto / Activision) - glide-wine configuration
# Glide 2.x (NC_V15.EXE -> glide2x.dll, 640x480 / 800x600)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Nightmare Creatures"
WIN_GAME_DIR="Activision/Nightmare Creatures"
RUN_CMD=("NC_V15.EXE")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
# Mixed-mode CD (Track 01 MODE1/2352 + Redbook Audio tracks).
CDIMG="${GAME_MEDIA_DIR}/nightmare_creatures.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Retail D:\setup.exe -> D:\splash\splash.exe -> InstallShield stalls on a black
# screen under Wine; the entire payload is uncompressed on the CD under data/,
# crh/, and help/. post_install() copies it directly and unpacks NC_V15.EXE.
INST_CMD=()
CONF_CMD=("ncsetup.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# Official v1.2a binary:
RUN_CMD_v12=("NC_V12.EXE")
RUN_GAMESCOPE_v12="640x480"

# Native Direct3D comparison baseline (-D3D, bypassing Glide):
RUN_CMD_d3d=("NC_V15.EXE" "-D3D")
RUN_WRAPPER_d3d="native"
RUN_GAMESCOPE_d3d="640x480"

# Built-in CPU software renderer comparison baseline (-PC):
RUN_CMD_sw_native=("NC_V15.EXE" "-PC")
RUN_WRAPPER_sw_native="native"
RUN_GAMESCOPE_sw_native="640x480"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -z "${CDDIR:-}" || ! -d "${CDDIR}/data" ]]; then
    echo "[glide-wine] Error: Nightmare Creatures CD not mounted at CDDIR='${CDDIR:-}'" >&2
    return 1
  fi

  echo "[glide-wine] Copying uncompressed Nightmare Creatures payload from CD into ${dest}..."
  mkdir -p "$dest" "$dest/crh" "$dest/help"
  cp -r "${CDDIR}/data/." "$dest/"
  if [[ -d "${CDDIR}/crh" ]]; then
    cp -r "${CDDIR}/crh/." "$dest/crh/"
  fi
  if [[ -d "${CDDIR}/help" ]]; then
    cp -r "${CDDIR}/help/." "$dest/help/"
  fi

  # Extract NC_V15.EXE (Glide Fix) and NC_V12.EXE (v1.2a) if present
  if command -v 7z >/dev/null 2>&1; then
    local p
    for p in "${PATCH_DIR}/Nightmare_Creatures_Glide_Fix.rar" "${PATCH_DIR}/Nightmare_Creatures_patch_v1.2a.rar"; do
      if [[ -f "$p" ]]; then
        echo "[glide-wine] Extracting $(basename "$p") into ${dest}..."
        7z x -y -o"$dest" "$p" >/dev/null
      fi
    done
  fi

  chmod -R u+w "$dest"
  chmod u+rx "$dest"/*.exe "$dest"/*.EXE 2>/dev/null || true
}
