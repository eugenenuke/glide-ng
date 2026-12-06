# Planet of Death / POD Gold (1997, Ubisoft) - glide-wine configuration
# Glide 2.x (PODX3DFX.EXE -> glide2x.dll, fixed 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Planet of Death"
WIN_GAME_DIR="UbiSoft/POD2_0"
RUN_CMD=("PODX3DFX.EXE")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/POD Gold.iso"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# UBISETUP.EXE is a legacy 16-bit/Win95 Ubisoft installer that fails under
# WoW64 Wine. Unpack the uncompressed CD payload natively in post_install().
INST_CMD=()
CONF_CMD=("PodHacks.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
# Note: Do NOT register Intel Indeo (ir41_32.dll) under Wine — avifile hangs
# after grSstWinClose on the Ubisoft splash. Without Indeo, POD skips the AVI cleanly.
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_software=("PODMMX.EXE")
RUN_WRAPPER_software="native"
RUN_GAMESCOPE_software="640x480"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local ubi_dir="${WINE_PREFIX}/drive_c/windows/UbiSoft"
  mkdir -p "$dest" "$ubi_dir"

  echo "[glide-wine] Extracting POD Gold payload from ${CDIMG##*/}..." >&2
  extract_iso "$CDIMG" "$dest" \
    DATA OSD GS.DLL LOADER.INI \
    PODX3DFX.EXE WPOD3DFX.EXE PODMMX.EXE WINPOD.EXE PODD3DX.EXE

  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"

  # Unpack PodHacks (fixes modern CPU detection + 16-bit desktop depth check)
  # and POD_P4AMD_Patcher into the game folder for one-click patching via ./run.sh setup.
  if [[ -f "${PATCH_DIR}/POD_Hacks.rar" ]]; then
    extract_patch "${PATCH_DIR}/POD_Hacks.rar" "$dest"
  fi
  if [[ -f "${PATCH_DIR}/POD_P4AMD_Patcher.rar" ]]; then
    extract_patch "${PATCH_DIR}/POD_P4AMD_Patcher.rar" "$dest"
  fi

  # Generate C:\windows\UbiSoft\Ubi.ini required by PODX3DFX.EXE
  write_crlf_file "${ubi_dir}/Ubi.ini" <<'EOF'
[SYSTEM]
Language=English
Cdrom=D:\

[POD2_0]
Directory=C:\UbiSoft\POD2_0\
DisplayMode=5
EOF
}
