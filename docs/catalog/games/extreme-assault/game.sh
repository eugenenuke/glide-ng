# Extreme Assault (1997 / v1.20-v1.23 Patches) — glide-dosbox config
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Extreme Assault"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/EA.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"  # optional host dir containing XA_E120..XA_A123 patches
DOS_GAME_DIR="BLUEBYTE/EXTREME"

# Cap DOS/4GW to 8 MB XMS for SETUP.EXE so nested CauseWay DRIVERS/SETSOUND.EXE has free XMS.
INST_CMD=("set DOS16M=:8192" "INSTALL.BAT")
CONF_CMD=("set DOS16M=:8192" "cd ${DOS_GAME_DIR}" "SETUP.EXE")
PATCH_CMD=("cd ${DOS_GAME_DIR}" "XA_E120.EXE" "XA_A121.EXE" "XA_A122.EXE" "XA_A123.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "XA_3DFX.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "XA.EXE")
RUN_CMD_lowcol=("cd ${DOS_GAME_DIR}" "XA.EXE forbid16bitcolor")

pre_patch() {
  # Uncomment and adjust filename if extracting patch archives automatically:
  # extract_patch "${GAME_MEDIA_DIR}/ea_patches.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
