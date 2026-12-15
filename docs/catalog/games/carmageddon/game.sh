# Carmageddon (1997 / Max Pack GOG & Retail 3dfx/Voodoo2) — glide-dosbox config
DEFAULT_VARIANT="v2"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Carmageddon"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/Carmageddon (Uncensored EU Version).cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"
DOS_GAME_DIR="GAMES/CARMA"
SPLAT_GAME_DIR="GAMES/CARSPLAT"

# Auto-detect GOG Max Pack installer first (preferred); fall back to Retail CD.
GOG_INSTALLER=""
for _cand in \
  "${GAME_MEDIA_DIR}/gog/setup_carmageddon_max_pack"*.exe \
  "${GAME_MEDIA_DIR}/setup_carmageddon_max_pack"*.exe; do
  if [[ -f "$_cand" ]]; then
    GOG_INSTALLER="$_cand"
    break
  fi
done
unset _cand

if [[ -n "$GOG_INSTALLER" ]]; then
  # GOG Max Pack: host-only unattended unpack via innoextract; CD image is GAME.CUE inside DOS_GAME_DIR.
  INST_CMD=()
  CDIMG="${DOS_GAME_DIR}/GAME.CUE"
else
  # Retail CD fallback: interactive DOSINST.BAT + optional 3dfx/Voodoo2 patches.
  [[ -n "${GAME_MEDIA_DIR:-}" && ! -f "$CDIMG" && -f "${GAME_MEDIA_DIR}/CARMA.cue" ]] && CDIMG="${GAME_MEDIA_DIR}/CARMA.cue"
  INST_CMD=("DOSINST.BAT")
fi

CONF_CMD=("cd ${DOS_GAME_DIR}" "SNDSETUP.EXE")
PATCH_CMD=()
SHELL_CMD=()

# Base game variants (GOG Max Pack & Retail)
RUN_CMD_v2=("cd ${DOS_GAME_DIR}" "VOODO2C.EXE")
RUN_CMD_v1=("cd ${DOS_GAME_DIR}" "3DFX.EXE")
RUN_ENV_v1=(GLIDE_NG_CARD_MODEL=VoodooGraphics)
RUN_CMD_hires=("cd ${DOS_GAME_DIR}" "CARMA.EXE -hires")
RUN_CMD_lowres=("cd ${DOS_GAME_DIR}" "CARMA.EXE")

# Splat Pack expansion variants (GOG Max Pack)
RUN_CMD_splat=("mount -u d" "imgmount d ${SPLAT_GAME_DIR}/SPLAT.CUE -t iso" "cd ${SPLAT_GAME_DIR}" "VOODO2C.EXE")
RUN_CMD_splat_v1=("mount -u d" "imgmount d ${SPLAT_GAME_DIR}/SPLAT.CUE -t iso" "cd ${SPLAT_GAME_DIR}" "CARMAV.EXE")
RUN_ENV_splat_v1=(GLIDE_NG_CARD_MODEL=VoodooGraphics)

# Helper: convert GOG .ogg audio tracks to raw PCM .bin (BINARY) so DOSBox-SVN
# plays CD music natively without SDL_sound, and rewrite .DAT -> Linux-safe .CUE.
_write_linux_cue() {
  local dir="$1" dat_name="$2" cue_name="$3" bin_name="$4"
  local src="${dir}/${dat_name}" dst="${dir}/${cue_name}"
  [[ -f "$src" ]] || return 0
  if command -v ffmpeg >/dev/null 2>&1; then
    local f
    for f in "${dir}"/MUSIC/Track*.ogg; do
      [[ -f "$f" ]] || continue
      ffmpeg -y -v error -i "$f" -f s16le -ar 44100 -ac 2 "${f%.ogg}.bin"
    done
    sed -e 's/\r$//' \
        -e "s|\"game\.gog\"|\"${bin_name}\"|Ig" \
        -e "s|\"splat\.gog\"|\"${bin_name}\"|Ig" \
        -e 's|Music\\|MUSIC/|Ig' \
        -e 's|\\|/|g' \
        -e 's|\.ogg" MP3|.bin" BINARY|Ig' \
        "$src" > "$dst"
  else
    sed -e 's/\r$//' \
        -e "s|\"game\.gog\"|\"${bin_name}\"|Ig" \
        -e "s|\"splat\.gog\"|\"${bin_name}\"|Ig" \
        -e 's|Music\\|MUSIC/|Ig' \
        -e 's|\\|/|g' \
        "$src" > "$dst"
  fi
}

post_install() {
  [[ -n "$GOG_INSTALLER" ]] || return 0

  if ! command -v innoextract >/dev/null 2>&1; then
    echo "[glide-dosbox] ERROR: innoextract is required to unpack ${GOG_INSTALLER}." >&2
    return 1
  fi

  local stage=".gog_carma_stage"
  rm -rf -- "$stage"
  mkdir -p "$stage" "GAMES"

  echo "[glide-dosbox] Unpacking GOG Carmageddon Max Pack..." >&2
  innoextract -s -d "$stage" "$GOG_INSTALLER"

  # GOG Max Pack splits files across $stage/app (scaffolding), $stage (main data),
  # and $stage/__support/app (DATA/KEYMAP*.TXT, OPTIONS.TXT, PATHS.TXT).
  rm -rf -- "./${DOS_GAME_DIR}" "./${SPLAT_GAME_DIR}"
  mkdir -p "./${DOS_GAME_DIR}" "./${SPLAT_GAME_DIR}"
  for _base in "${stage}/app" "${stage}" "${stage}/__support/app"; do
    [[ -d "${_base}/CARMA" ]]    && cp -rf "${_base}/CARMA/."    "./${DOS_GAME_DIR}/"
    [[ -d "${_base}/CARSPLAT" ]] && cp -rf "${_base}/CARSPLAT/." "./${SPLAT_GAME_DIR}/"
  done
  unset _base
  _write_linux_cue "./${DOS_GAME_DIR}" "GAME.DAT" "GAME.CUE" "GAME.GOG"
  _write_linux_cue "./${SPLAT_GAME_DIR}" "SPLAT.DAT" "SPLAT.CUE" "SPLAT.GOG"

  rm -rf -- "$stage"
  chmod -R u+w "./${DOS_GAME_DIR}" "./${SPLAT_GAME_DIR}" 2>/dev/null || true
}

pre_patch() {
  # Retail fallback: if not using GOG, unpack optional 3dfx/Voodoo2 patches when present.
  if [[ -z "$GOG_INSTALLER" && -n "${GAME_MEDIA_DIR:-}" ]]; then
    for _p in "${GAME_MEDIA_DIR}/CARV24ROW.ZIP" "${GAME_MEDIA_DIR}/Carmageddon_3dfx.7z" \
              "${GAME_MEDIA_DIR}/carma_voodoo2.zip" "${GAME_MEDIA_DIR}/Carmageddon_3dfxV2.7z"; do
      [[ -f "$_p" ]] && extract_patch "$_p" "./${DOS_GAME_DIR}"
    done
    unset _p
  fi
}

post_patch() {
  rm -f "./${DOS_GAME_DIR}/Voodo2S.exe"
  strip_glide_ovl "./${DOS_GAME_DIR}"
  [[ -d "./${SPLAT_GAME_DIR}" ]] && strip_glide_ovl "./${SPLAT_GAME_DIR}"
  # Retail Voodoo1 binary is CARMAV.EXE if 3DFX.EXE is absent
  if [[ ! -f "./${DOS_GAME_DIR}/3DFX.EXE" && -f "./${DOS_GAME_DIR}/CARMAV.EXE" ]]; then
    cp -f "./${DOS_GAME_DIR}/CARMAV.EXE" "./${DOS_GAME_DIR}/3DFX.EXE"
  fi
}
