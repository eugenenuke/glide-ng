# Prost Grand Prix (1998 — 3dfx DOS) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Prost Grand Prix"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/Prost_Grand_Prix.iso}"
# PATCH_DIR="${GAME_MEDIA_DIR}/patches"  # optional host dir (no retail patch required)
DOS_GAME_DIR="PGP"

# During SETUP.BAT, answer Y to 3dfx card and N to installing legacy v2.43 runtime libraries
INST_CMD=("SETUP.BAT")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETSOUND.EXE")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "PGP.BAT")

GAME_ENV=()

post_install() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
