# Burnout: Championship Drag Racing (1998 / v1.23 Glide Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Burnout"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/BURNOUT.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"  # optional host dir containing v1.23 Glide patch (burn123h.exe)
DOS_GAME_DIR="BURNOUT"

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETSOUND.BAT")
PATCH_CMD=("cd ${DOS_GAME_DIR}" "burn123h.exe -d -o")
SHELL_CMD=()
RUN_CMD=("cd ${DOS_GAME_DIR}" "BURNOUT.EXE")

post_install() {
  echo 'D:\' > "./${DOS_GAME_DIR}/BURNOUT.CFG"
}

pre_patch() {
  # Uncomment and adjust filename if extracting the v1.23 patch archive automatically:
  # extract_patch "${GAME_MEDIA_DIR}/burn123h.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
