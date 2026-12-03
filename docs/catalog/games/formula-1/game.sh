# Formula 1 (1996/1997, Bizarre Creations / Psygnosis) - glide-wine configuration
# Glide 2.x (f1win.exe -> glide2x.dll, fixed 640x480); quartz=d bypasses MPEG-1 intro hang

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Formula 1"
WIN_GAME_DIR="Psygnosis/Formula1"
RUN_CMD=("f1win.exe")

# Formula 1 closes and reopens grSstWinOpen() after the splash; bind directly
# to f1win.exe's host HWND (GLIDE_NG_WIN32_OVERLAY=0) so GNOME/Gamescope do not
# lose the recreated overlay window. Uncomment SST_*_GAMMA=1.7 for brighter menus.
DEFAULT_GAMESCOPE=""
# GAME_ENV=("SST_GAMMA=1.7" "SSTV2_GAMMA=1.7" "GLIDE_NG_WIN32_OVERLAY=0")
GAME_ENV=("GLIDE_NG_WIN32_OVERLAY=0")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Formula 1 (Europe) (En,Fr,De,Es,It).cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# SETUP.EXE is a 16-bit Wise installer (crashes WoW64 winevdm); post_install()
# unpacks it natively via glide-ng's pure-Python extract_wise.py instead.
INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
# quartz=d skips DirectShow MPEG-1 intro if 32-bit quartz decoder is unavailable
DLL_OVERRIDES=("quartz=d")
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_d3d=("f1d3d.exe")
RUN_WRAPPER_d3d="native"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local bin="${CDIMG%.cue}.bin"
  local stage="${WINE_PREFIX}/.f1_install_stage"
  local repo="${REPO_ROOT:-${GLIDE_NG_REPO:-}}"

  if [[ -z "$repo" || ! -f "${repo}/scripts/dos_diag.py" || ! -f "${repo}/tools/glide-dosbox/lib/extract_wise.py" ]]; then
    echo "Error: glide-ng helper scripts not found; set GLIDE_NG_REPO to your glide-ng checkout." >&2
    return 1
  fi
  if [[ ! -f "$bin" ]]; then
    echo "Error: Formula 1 disc image not found: ${bin}" >&2
    return 1
  fi

  rm -rf -- "$stage"
  mkdir -p "$dest" "$stage/iso" "$stage/wise"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting SETUP.EXE from Formula 1 disc..." >&2
  python3 "${repo}/scripts/dos_diag.py" disc extract "$bin" SETUP.EXE --out "$stage/iso" >/dev/null
  echo "[glide-wine] Unpacking Wise installer SETUP.EXE (preserving subdirs)..." >&2
  python3 "${repo}/tools/glide-dosbox/lib/extract_wise.py" "${stage}/iso/SETUP.EXE" "$stage/wise" >/dev/null
  merge_tree_ci "$stage/wise" "$dest"

  mkdir -p "${dest}/hiscore"
  # Multi-language Wise archive includes En/Fr/De/Es/It lang.txt; ensure English default
  [[ -d "${dest}/ingame" ]] && printf 'ENG\r\n' > "${dest}/ingame/lang.txt"

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" && -d "$PATCH_DIR" ]] || return 0

  local stage="${WINE_PREFIX}/.f1_patch_stage"
  local sfx="" archive=""
  rm -rf -- "$stage"
  mkdir -p "$stage/rar" "$stage/zip"

  sfx="$(find "$PATCH_DIR" -maxdepth 2 -type f -iname 'Formula1_Cyrix_3dfx.EXE' | head -n 1 || true)"
  if [[ -z "$sfx" ]]; then
    archive="$(find "$PATCH_DIR" -maxdepth 2 -type f \( -iname 'Formula_1_3dfx_patch.rar' -o -iname '*3dfx*.rar' -o -iname '*3dfx*.zip' \) | LC_ALL=C sort | head -n 1 || true)"
    if [[ -z "$archive" ]]; then
      rm -rf -- "$stage"
      return 0
    fi
    extract_patch "$archive" "$stage/rar"
    sfx="$(find "$stage/rar" -maxdepth 2 -type f -iname 'Formula1_Cyrix_3dfx.EXE' | head -n 1 || true)"
    if [[ -z "$sfx" ]]; then
      echo "Error: Formula1_Cyrix_3dfx.EXE not found inside ${archive}" >&2
      rm -rf -- "$stage"
      return 1
    fi
  fi

  if ! command -v 7z >/dev/null 2>&1; then
    echo "Error: 7z is required to unpack ${sfx}." >&2
    rm -rf -- "$stage"
    return 1
  fi

  echo "[glide-wine] Unpacking Formula 1 Cyrix/3dfx patch (ZIP SFX)..." >&2
  7z x -y "-o${stage}/zip" "$sfx" >/dev/null
  merge_tree_ci "$stage/zip" "$dest"

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}
