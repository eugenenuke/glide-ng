# Mortal Kombat 4 (1998, Eurocom / Midway) - glide-wine configuration
# Glide 2.x (Mortal Kombat 4.exe -> glide2x.dll, 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Mortal Kombat 4"
WIN_GAME_DIR="Program Files/Mortal Kombat 4"
RUN_CMD=("Mortal Kombat 4.exe")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Mortal Kombat 4.ccd"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

INST_CMD=("D:\\SETUP.EXE")
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local exe="${dest}/Mortal Kombat 4.exe"
  local patch_rar="${PATCH_DIR}/Mortal_Kombat_4_Patch_2.rar"

  if [[ -f "$patch_rar" && -d "$dest" ]] && command -v 7z >/dev/null 2>&1; then
    echo "[glide-wine] Applying patched Mortal Kombat 4 Patch 3 executable..."
    7z e -so "$patch_rar" "Mortal Kombat 4 Patch 3.exe" > "$exe"
    chmod u+rx "$exe"
  fi
}
