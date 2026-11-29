# The Elder Scrolls Adventures: Redguard (1998 — 3dfx DOS) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="gng"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/The Elder Scrolls Adventures. Redguard"
INSTALL_CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/RedguardCD1.iso}"  # Disc 1 (Install CD; Win16 InstallShield)
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/RedguardCD2.cue}"          # Disc 2 (Play CD; .SMK cutscenes + CD audio)
DOS_GAME_DIR="REDGUARD"
C_FREESIZE="512"  # Mandatory: Redguard aborts under DOSBox's default 250 MB free-space cap

# Disc 1 SETUP.EXE is a 16-bit Win16 InstallShield installer; pre_install() unpacks
# DATA1.CAB + unmodified retail Rgfx.exe / Rg.exe directly on Linux without Wine.
INST_CMD=()
CONF_CMD=("cd ${DOS_GAME_DIR}\\SOUND" "SETSOUND.EXE")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "RGFX.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "RG.EXE")

pre_install() {
  local src="${INSTALL_CDIMG:?Set INSTALL_CDIMG (or GAME_MEDIA_DIR) to RedguardCD1.iso or its mount directory}"
  local dest="./${DOS_GAME_DIR}"
  local tmp_iso
  tmp_iso="$(mktemp -d)"
  extract_iso "$src" "$tmp_iso" DATA1.CAB Rgfx.exe Rg.exe || { rm -rf "$tmp_iso"; return 1; }
  local cab rgfx rg
  cab="$(find "$tmp_iso" -maxdepth 1 -type f -iname 'data1.cab' | head -n 1)"
  rgfx="$(find "$tmp_iso" -maxdepth 1 -type f -iname 'rgfx.exe' | head -n 1)"
  rg="$(find "$tmp_iso" -maxdepth 1 -type f -iname 'rg.exe' | head -n 1)"
  if [[ -z "$cab" || -z "$rgfx" || -z "$rg" ]]; then
    echo "Error: expected DATA1.CAB, Rgfx.exe, and Rg.exe inside ${src}." >&2
    rm -rf "$tmp_iso"
    return 1
  fi
  extract_installshield "$cab" "$dest" || { rm -rf "$tmp_iso"; return 1; }
  install -m 0644 "$rgfx" "${dest}/RGFX.EXE"
  install -m 0644 "$rg" "${dest}/RG.EXE"
  rm -rf "$tmp_iso"
}

post_install() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
