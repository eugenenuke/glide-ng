# Archimedean Dynasty (1996 / Oct 1997 3dfx Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Archimedean Dynasty"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/AD.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"  # optional host dir (mounted as P:); v1.120 + AD_3Dfx patches
DOS_GAME_DIR="BLUEBYTE/AD"

# Cap DOS/4GW to 8 MB XMS for SETUP.EXE so nested CauseWay SFX\DRV\SETSOUND.EXE has free XMS.
INST_CMD=("set DOS16M=:8192" "INSTALL.BAT")
CONF_CMD=("set DOS16M=:8192" "cd ${DOS_GAME_DIR}" "SETUP.EXE")
PATCH_CMD=()
SHELL_CMD=()

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "AD3DFX.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "AD2.EXE")

pre_patch() {
  # Uncomment and adjust filenames if applying extracted patch archives automatically:
  # extract_patch "${GAME_MEDIA_DIR}/ad_1120.zip" "./${DOS_GAME_DIR}"
  # extract_patch "${GAME_MEDIA_DIR}/ad_3dfx.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
