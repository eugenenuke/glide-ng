# Descent (1995 / D1_3Dfx Beta 01 Win32 Port, Parallax / Interplay) - glide-wine configuration
# Glide 2.x (D1_3DFX.EXE -> glide2x.dll, 640x480 VideoMode=0 or 800x600 VideoMode=1)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Descent"
WIN_GAME_DIR="Descent"
RUN_CMD=("D1_3DFX.EXE")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_800=("D1_3DFX.EXE")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_nosound=("D1_3DFX.EXE" "-nosound")

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local iso="${GAME_MEDIA_DIR}/Descent I.iso"
  local stage="${WINE_PREFIX}/.descent_stage"

  rm -rf -- "$stage"
  mkdir -p "$dest" "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  if [[ -f "$iso" ]]; then
    echo "[glide-wine] Extracting Descent I.iso into ${dest}..." >&2
    extract_iso "$iso" "$stage"
    if [[ -d "${stage}/descent" ]]; then
      merge_tree_ci "${stage}/descent" "$dest"
    else
      merge_tree_ci "$stage" "$dest"
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local rar15="${PATCH_DIR}/Descent_10_15_Patch.rar"
  local rar3dfx="${PATCH_DIR}/Descent_3dfx_Patch.rar"
  local stage="${WINE_PREFIX}/.descent_patch_stage"
  [[ -d "$dest" ]] || return 0

  rm -rf -- "$stage"
  mkdir -p "$stage"

  # 1. Apply DOS v1.0 -> v1.5 patch via native DOSBox (interactive RTPatch prompt)
  if [[ -f "$rar15" ]]; then
    echo "[glide-wine] Applying Descent v1.0 -> v1.5 patch via DOSBox..." >&2
    extract_patch "$rar15" "${stage}/v15"
    cp -f "${stage}/v15"/PATCH.* "$dest/" 2>/dev/null || true
    dosbox \
      -c "mount c \"${dest}\"" \
      -c "c:" \
      -c "PATCH.EXE" \
      -c "exit" || true
    rm -f "$dest"/PATCH.EXE "$dest"/PATCH.RTD "$dest"/PATCH.RTP
  fi

  # 2. Extract d13dfxb1.exe (RAR SFX) and run DOS D13DINST.EXE via native DOSBox
  if [[ -f "$rar3dfx" ]]; then
    extract_patch "$rar3dfx" "${stage}/3dfx_rar"
    if [[ -f "${stage}/3dfx_rar/d13dfxb1.exe" ]]; then
      mkdir -p "${stage}/3dfx"
      7z x -y "-o${stage}/3dfx" "${stage}/3dfx_rar/d13dfxb1.exe" >/dev/null
      echo "[glide-wine] Launching DOS D13DINST.EXE via DOSBox (confirm default C:\\DESCENT\\)..." >&2
      dosbox \
        -c "mount c \"${WINE_PREFIX}/drive_c\"" \
        -c "mount d \"${stage}/3dfx\"" \
        -c "d:" \
        -c "D13DINST.EXE" \
        -c "exit"
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}
