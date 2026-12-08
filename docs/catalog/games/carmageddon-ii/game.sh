# Carmageddon II: Carpocalypse Now (1998, Stainless Software / SCi) - glide-wine configuration
# Glide 2.x (CARMA2_HW.EXE -> glide2x.dll, 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Carmageddon II"
WIN_GAME_DIR="Program Files (x86)/SCi/Carmageddon II"
# CARMA2_HW.EXE defaults directly to 3dfx Glide 2.x (no setup dialog required)
RUN_CMD=("CARMA2_HW.EXE")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
# Mixed-mode CD (Track 01 MODE1/2352 + Tracks 02-05 Redbook Audio).
CDIMG="${GAME_MEDIA_DIR}/CARMAGEDDON 2.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock SETUP.EXE is a 16-bit InstallShield binary (fails under win64 WoW64);
# copy the uncompressed /carma payload directly from the CD in post_install().
INST_CMD=()
CONF_CMD=("carma2.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# Native Direct3D comparison baseline (bypassing Glide):
RUN_CMD_d3d=("CARMA2_HW.EXE" "-D3D")
RUN_WRAPPER_d3d="native"

# Built-in CPU software renderer comparison baseline:
RUN_CMD_sw_native=("CARMA2_SW.EXE")
RUN_WRAPPER_sw_native="native"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local marker="${dest}/.cd_copied"

  if [[ -f "$marker" ]]; then
    echo "[glide-wine] Carmageddon II payload already copied; skipping."
    return 0
  fi

  local src="${CD_MOUNT_POINT:-}"
  if [[ -z "$src" || ! -d "$src/carma" ]]; then
    echo "[glide-wine] ERROR: Carmageddon II CD is not mounted." >&2
    return 1
  fi

  echo "[glide-wine] Copying uncompressed Carmageddon II payload from CD into ${dest}..."
  mkdir -p "$dest"
  cp -r "${src}/carma/." "$dest/"
  chmod -R u+w "$dest"
  if [[ -d "${src}/data" ]]; then
    mkdir -p "$dest/data"
    cp -r "${src}/data/." "$dest/data/"
    chmod -R u+w "$dest/data"
  fi

  # Apply official v1.2/2.0 unpacked executables (bypasses SafeDisc v1 .icd wrapper)
  local patch_rar="${PATCH_DIR}/Carmageddon_2_Carapocalypse_Now_US_EU_nglide_fix.rar"
  if [[ -f "$patch_rar" ]] && command -v 7z >/dev/null 2>&1; then
    echo "[glide-wine] Extracting official v1.2/2.0 patch archive into ${dest}..."
    7z x -y -o"$dest" "$patch_rar" >/dev/null
    chmod -R u+w "$dest"
  fi

  touch "$marker"
  echo "[glide-wine] Carmageddon II payload installed cleanly."
}
