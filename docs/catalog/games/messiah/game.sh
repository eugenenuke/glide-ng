# Messiah (2000, Shiny Entertainment / Interplay) - glide-wine configuration
# Glide 3.x (MessiahGlide3x.exe -> glide3x.dll, Voodoo5 PIXEXT 4x AA / Voodoo3 / Voodoo2)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Messiah"
WIN_GAME_DIR="Program Files (x86)/Shiny/Messiah"
# -i skips intro movies; remove -i to play startup cinematics
RUN_CMD=("MessiahGlide3x.exe" "-i")

DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
# Gameplay uses Redbook Audio CD2 (33 tracks, mounted raw via CDEmu); install uses Data CD1.
CDIMG="${GAME_MEDIA_DIR}/mess2.cue"
CDIMG_INSTALL="${GAME_MEDIA_DIR}/mess1.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"
BINARY_PATCHES=("messiah/mci-resume-fix")

INST_CMD=("D:\\SETUP.EXE")
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("MessiahGlide3x.exe" "-i")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("MessiahGlide3x.exe" "-i")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("MessiahGlide3x.exe" "-i")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_1280=("MessiahGlide3x.exe" "-i")
RUN_GAMESCOPE_1280="1280x1024"

RUN_CMD_1600=("MessiahGlide3x.exe" "-i")
RUN_GAMESCOPE_1600="1600x1200"

RUN_CMD_d3d=("MessiahD3D.exe" "-i")
RUN_WRAPPER_d3d="native"

# === Lifecycle Hooks ==========================================================
_messiah_disable_ereg() {
  local dest="$1"
  local reg32="${dest}/EREG2000/Reg32.exe"
  if [[ -f "$reg32" ]]; then
    mv -f "$reg32" "${reg32}.disabled"
    echo "[glide-wine] Disabled Interplay EREG2000 registration popup (Reg32.exe.disabled)." >&2
  fi
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || return 0
  _messiah_disable_ereg "$dest"
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local rar12="${PATCH_DIR}/Messiah_patch_v12.rar"
  [[ -d "$dest" ]] || { echo "Error: game not installed in ${dest}; run './run.sh install' first." >&2; return 1; }
  [[ -f "$rar12" ]] || return 0

  local stage
  stage="$(mktemp -d)"
  mkdir -p "${stage}/rar" "${stage}/cab" "${stage}/root"

  echo "[glide-wine] Extracting Messiah v1.2 patch (${rar12})..." >&2
  extract_patch "$rar12" "${stage}/rar"

  # 1. Unpack InstallShield data1.cab (Messiah.cmp, language files, wepfont, SafeMode bats)
  local cab
  cab="$(find "${stage}/rar" -maxdepth 2 -iname 'data1.cab' -type f | head -n 1 || true)"
  if [[ -n "$cab" ]]; then
    if ! command -v unshield >/dev/null 2>&1; then
      rm -rf -- "$stage"
      echo "Error: 'unshield' is required to unpack ${cab}." >&2
      return 1
    fi
    unshield -d "${stage}/cab" x "$cab" >/dev/null
    if [[ -d "${stage}/cab/Program_Executable_Files" ]]; then
      merge_tree_ci "${stage}/cab/Program_Executable_Files" "$dest"
    fi
  fi

  # 2. Merge v1.2 executables & docs case-insensitively (overwrites uppercase MESSIAHGLIDE3X.EXE)
  local f
  for f in MessiahGlide3x.exe MessiahD3D.exe readme.txt readmef.txt readmeg.txt readmei.txt readmes.txt update.txt; do
    [[ -f "${stage}/rar/${f}" ]] && cp -f "${stage}/rar/${f}" "${stage}/root/${f}"
  done
  merge_tree_ci "${stage}/root" "$dest"

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  _messiah_disable_ereg "$dest"
  strip_glide_dlls -r "$dest"
  echo "[glide-wine] Applied Messiah v1.2 patch to ${dest}." >&2
}
