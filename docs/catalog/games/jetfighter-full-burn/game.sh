# JetFighter: Full Burn (1998 / Update #1 v1.27) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/JetFighter Full Burn"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/FULLBURN1.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}/patches"  # optional host dir containing Update #1 (fullburnupdate1.exe)
DOS_GAME_DIR="JFFB"

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "INSTALL.EXE")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

RUN_CMD=("cd ${DOS_GAME_DIR}" "FB.EXE")

GAME_ENV=()

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
