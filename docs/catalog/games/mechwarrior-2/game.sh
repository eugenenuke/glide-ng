# MechWarrior 2: 31st Century Combat — Titanium Edition (1998, Activision) - glide-wine configuration
# 16-bit Titanium Edition using plugin/zglide.dll -> glide2x.dll (Glide 2.x, fixed 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/MechWarrior 2"
WIN_GAME_DIR="Mech2Titanium"
RUN_CMD=("Mw2win.exe")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Mechwarrior2Titanium.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"
BINARY_PATCHES=(
  "mechwarrior-2/mw2shell-bitblt-fix"
  "mechwarrior-2/wail32-wine-timer-fix"
)

# D:\Install\SETUP.EXE is a 16-bit Win16 InstallShield 5 bootstrapper (data1.cab
# has 0 files); post_install() extracts the uncompressed files natively instead.
INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# Use --variant=mechvm if you applied MechVM's realMW2Win.exe wrapper
RUN_CMD_mechvm=("realMW2Win.exe")

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local bin="${CDIMG%.cue}.bin"
  local stage="${WINE_PREFIX}/.mw2_stage"

  if [[ ! -f "$bin" ]]; then
    echo "Error: MechWarrior 2 Titanium disc image not found: ${bin}" >&2
    return 1
  fi

  rm -rf -- "$stage"
  mkdir -p "$dest" "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting MechWarrior 2 Titanium (16-bit) from ${bin}..." >&2
  extract_iso "$bin" "$stage" Install Smk launch

  # Order matters: Install/data first, then overlay Install/16bit so the 16-bit
  # Titanium MW2SHELL.DLL (508 KB) replaces the 8-bit copy (517 KB).
  merge_tree_ci "${stage}/Install/data" "$dest"
  merge_tree_ci "${stage}/Install/16bit" "$dest"
  if [[ -d "${stage}/Smk" ]]; then
    mkdir -p "${dest}/smk"
    merge_tree_ci "${stage}/Smk" "${dest}/smk"
  fi
  if [[ -d "${stage}/launch" ]]; then
    mkdir -p "${dest}/launch"
    merge_tree_ci "${stage}/launch" "${dest}/launch"
  fi

  # Select 3dfx Glide 2.x plugin (plugin/zglide.dll); MW2SHELL.DLL reads rend.cfg
  # (256-byte NUL-padded) on startup and otherwise defaults alphabetically to dx5draw.dll.
  printf 'zglide.dll' > "${dest}/dllfile.ini"
  python3 -c 'import sys; open(sys.argv[1], "wb").write(b"zglide.dll".ljust(256, b"\x00"))' "${dest}/rend.cfg"

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || return 0
  strip_glide_dlls -r "$dest"
}
