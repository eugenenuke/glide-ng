# Screamer 2 (1996 / Dynamic Voodoo2 GLIDE2X.OVL Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="gng"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Screamer 2"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/SCREAM2.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}/patches"  # optional host dir containing dynamic Voodoo2 s2_3dfx.exe patch
DOS_GAME_DIR="S2"

# Cap CPU cycles during INSTALL.BAT / SETUP.EXE to avoid exception 00h divide-by-zero
INST_CMD=("cycles fixed 75000" "INSTALL.BAT")
CONF_CMD=("cd ${DOS_GAME_DIR}" "cycles fixed 75000" "SETUP.EXE")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "S2_3DFX.EXE")
RUN_CMD_hires=("cd ${DOS_GAME_DIR}" "START65H.EXE")
RUN_CMD_lowres=("cd ${DOS_GAME_DIR}" "START65L.EXE")

GAME_ENV=()

pre_patch() {
  # Uncomment and adjust filename if extracting the dynamic Voodoo2 patch archive automatically:
  # extract_patch "${GAME_MEDIA_DIR}/s2_3dfx_voodoo2.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
