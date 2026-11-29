# Pył (1998 — 3dfx DOS) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Pyl"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/Pyl.iso}"
# PATCH_DIR="${GAME_MEDIA_DIR}/patches"  # optional host dir for update/translation archives
DOS_GAME_DIR="PYL"

# Copies retail ISO directly into C:\PYL and creates writable PLAYER\ directory (alternative to PYLINST.EXE)
INST_CMD=("c:" "md ${DOS_GAME_DIR}" "XCOPY D:\\*.* C:\\${DOS_GAME_DIR}\\ /S /E /Y" "cd ${DOS_GAME_DIR}" "md PLAYER")
CONF_CMD=("cd ${DOS_GAME_DIR}")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "PYL.EXE -V1")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "PYL.EXE -V2")

post_install() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}

pre_patch() {
  # Uncomment and adjust filenames if extracting optional update/language patch archives automatically:
  # extract_patch "${GAME_MEDIA_DIR}/pyl_update_patch.zip" "./${DOS_GAME_DIR}"
  # extract_patch "${GAME_MEDIA_DIR}/pyl_english.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
