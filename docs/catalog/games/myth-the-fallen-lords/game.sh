# Myth: The Fallen Lords (1997, Bungie) - glide-wine configuration
# Retail v1.2 CD + Project Magma v1.5 Build 264 (with 3dfx texture_bank_descriptor fix)

GAME_MEDIA_DIR="${MEDIA_DIR}/Myth/Myth: The Fallen Lords"
WIN_GAME_DIR="Myth"

# Fake D: CD symlink setup in post_install()/post_patch() satisfies retail CD checks disc-free.
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
)

# Fixes retail v1.2 GlobalMemoryStatus >2 GiB RAM startup dialog on modern hosts.
GAME_ENV=("WINE_LARGE_ADDRESS_AWARE=0")

# Scale 640x480 DirectDraw intro videos, menus, and 3Dfx gameplay cleanly and
# confine the cursor on multi-monitor setups (glide-ng hides the OS cursor
# automatically during fullscreen 3Dfx gameplay).
DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("--force-grab-cursor")

INST_CMD=()
PATCH_CMD=()
BINARY_PATCHES=("myth-the-fallen-lords/v15-3dfx-bank-table")
RUN_CMD=("Myth_TFL.exe")

# Alternate builds/renderers (--variant=NAME)
RUN_CMD_v12=("MYTH_TFL_v12.EXE")

RUN_CMD_opengl=("Myth_TFL.exe")
RUN_WRAPPER_opengl="native"

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/Myth The Fallen Lords.bin"
  mkdir -p "$dest"

  echo "[glide-wine] Extracting Myth CD payload from ${img##*/}..." >&2
  extract_iso "$img" "$dest" \
    MYTH_TFL.EXE SMACKW32.DLL MCLIENT.DLL UBER.DLL README.TXT TENGAME.INI TAGS

  chmod -R u+w -- "$dest"

  # Preserve retail v1.2 executable for --variant=v12 comparison before v1.5 patch.
  if [[ -f "${dest}/myth_tfl.exe" ]]; then
    cp -f -- "${dest}/myth_tfl.exe" "${dest}/MYTH_TFL_v12.EXE"
  elif [[ -f "${dest}/MYTH_TFL.EXE" ]]; then
    cp -f -- "${dest}/MYTH_TFL.EXE" "${dest}/MYTH_TFL_v12.EXE"
  fi

  # Remove netonly marker so Single Player campaign & cutscenes unlock cleanly.
  find "$dest" -iname 'netonly' -delete 2>/dev/null || true

  strip_glide_dlls "$dest"
  setup_fake_cd "$WINE_PREFIX" "d" "$dest" "MYTH_TFL"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local upd="${PATCH_DIR}/MythTFL_15_Update.exe"
  local stage="${WINE_PREFIX}/.myth_patch_stage"

  if [[ ! -f "$upd" ]]; then
    echo "Error: Project Magma v1.5 updater not found: ${upd}" >&2
    return 1
  fi
  if ! command -v 7z >/dev/null 2>&1; then
    echo "Error: '7z' is required to unpack ${upd}." >&2
    return 1
  fi

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"

  echo "[glide-wine] Extracting Project Magma v1.5 Build 264 from ${upd##*/}..." >&2
  7z x -aos -x!'$PLUGINSDIR*' "-o${stage}" "$upd" >/dev/null

  # Avoid duplicate mixed-case EXEs on Linux filesystems.
  rm -f -- "${dest}/myth_tfl.exe" "${dest}/MYTH_TFL.EXE" "${dest}/smackw32.dll"

  merge_tree_ci "$stage" "$dest"
  rm -rf -- "$stage"

  find "$dest" -iname 'netonly' -delete 2>/dev/null || true

  if [[ -f "${dest}/Myth_TFL.exe" ]]; then
    cp -f -- "${dest}/Myth_TFL.exe" "${dest}/Myth_TFL_v15_orig.exe"
  fi

  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
  setup_fake_cd "$WINE_PREFIX" "d" "$dest" "MYTH_TFL"
}
