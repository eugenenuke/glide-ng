# Tie Break Tennis (1998 — 3dfx DOS) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="gng"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Tie Break Tennis"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/Tie Break Tennis.cue}"
DOS_GAME_DIR="TIEBREAK"

INST_CMD=("DOSINST.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETUP.EXE")
SHELL_CMD=("cd ${DOS_GAME_DIR}")

RUN_CMD=("cd ${DOS_GAME_DIR}" "TENNIS.EXE")

post_install() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
