# Lands of Lore: Guardians of Destiny (1997 / v1.30e 3dfx Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Lands of Lore"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/LOLG_CD1.iso}"
# PATCH_DIR="${GAME_MEDIA_DIR}/patches"  # optional host dir containing official v1.30e patch
DOS_GAME_DIR="WESTWOOD/LOLG"

INST_CMD=("SETUP.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETUP.EXE")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

RUN_CMD=("cd ${DOS_GAME_DIR}" "LOLG.EXE")

GAME_ENV=()

pre_patch() {
  # Uncomment and adjust filename if extracting the official v1.30e 3dfx patch automatically:
  # extract_patch "${GAME_MEDIA_DIR}/LOLG_130e.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
