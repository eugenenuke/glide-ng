# Time Warriors (1997, Silmarils / Interplay) - glide-wine configuration
# Glide 2.11 (_ST_3DFX.EXE -> glide.dll, VoodooGraphics, fixed 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Time Warriors"
WIN_GAME_DIR="TimeWarriors"
RUN_CMD=("_ST_3DFX.EXE")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
# Mount TIMEWAR.cue via CDEmu on D: for Red Book CD audio (tracks 2-13), while
# exposing extracted assets (with reflinked *.FLC) on E: via _start.cdp = E:\.
CDIMG="${GAME_MEDIA_DIR}/TIMEWAR.cue"
CD_METHOD="auto"
BINARY_PATCHES=("time-warriors/mem-signed-overflow")

INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|e:|REG_SZ|cdrom'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_soft=("_START.EXE")
RUN_WRAPPER_soft="native"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/TIMEWAR.img"
  local stage="${WINE_PREFIX}/.timewar_stage"

  rm -rf -- "$stage"
  mkdir -p "$dest" "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  if [[ -f "$img" ]]; then
    echo "[glide-wine] Extracting Time Warriors disc into ${dest}..." >&2
    extract_iso "$img" "$stage"
    merge_tree_ci "$stage" "$dest"
  fi

  # Expose extracted assets on E: (label TIMEWAR) and point _start.cdp at E:\ (no trailing newline!)
  # Use independent (reflink) copies of *.FLC in .cd_drive_e so _ST_3DFX.EXE's exclusive
  # CreateFileA(dwShareMode=0) fallback from C: -> E: does not hit STATUS_SHARING_VIOLATION.
  setup_fake_cd "$WINE_PREFIX" "e" "$dest" "TIMEWAR"
  local flc
  for flc in "$dest"/*.FLC "$dest"/*.flc; do
    [[ -f "$flc" ]] || continue
    rm -f "${WINE_PREFIX}/.cd_drive_e/${flc##*/}"
    cp --reflink=auto "$flc" "${WINE_PREFIX}/.cd_drive_e/${flc##*/}"
  done
  printf 'E:\\' > "${dest}/_start.cdp"
  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}
