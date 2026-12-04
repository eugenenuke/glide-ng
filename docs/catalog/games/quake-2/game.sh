# Quake II (1997, id Software) - glide-wine configuration
# Retail CD + Official v3.20 patch + Nov 1997 Voodoo Graphics (SST-1) MiniGL (3dfxgl.dll)
# Requires card_model = VoodooGraphics (set in catalog glide-ng.ini / glide-ng.hq.ini).
# Set APPLY_PATCH_324=1 ./run.sh patch to overlay Knightmare v3.24 (pass +set gl_newtextureformat 0 if needed).

GAME_MEDIA_DIR="${MEDIA_DIR}/Quake II"
WIN_GAME_DIR="Quake2"

# Mixed-mode CD carries Sonic Mayhem Red Book CD audio on tracks 02-11.
CDIMG="${GAME_MEDIA_DIR}/Quake2.cue"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

APPLY_PATCH_324="${APPLY_PATCH_324:-0}"

# Gamescope scales cleanly, confines mouse, and avoids bare-desktop XWayland GDI 10Hz throttle.
DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

INST_CMD=()
PATCH_CMD=()
# Omit +set gl_mode so resolution chosen in Video menu persists in config.cfg.
RUN_CMD=("quake2.exe" "+set" "vid_ref" "gl" "+set" "gl_driver" "3dfxgl" "+set" "vid_fullscreen" "1")

# Alternate no-CD audio, timedemo, CTF, & comparison baselines (--variant=NAME)
RUN_CMD_nocd=("quake2.exe" "+set" "vid_ref" "gl" "+set" "gl_driver" "3dfxgl" "+set" "vid_fullscreen" "1" "+set" "cd_nocd" "1")
RUN_CMD_timedemo=("quake2.exe" "+set" "vid_ref" "gl" "+set" "gl_driver" "3dfxgl" "+set" "vid_fullscreen" "1" "+set" "cd_nocd" "1" "+set" "timedemo" "1" "+map" "demo1.dm2")
RUN_ENV_timedemo=("GLIDE_NG_HUD=fps,position=tr" "GLIDE_NG_VSYNC=0" "GLIDE_NG_MAX_FPS=0")
RUN_CMD_ctf=("quake2.exe" "+set" "game" "ctf" "+set" "vid_ref" "gl" "+set" "gl_driver" "3dfxgl" "+set" "vid_fullscreen" "1")

RUN_CMD_gl=("quake2.exe" "+set" "vid_ref" "gl" "+set" "gl_driver" "opengl32" "+set" "vid_fullscreen" "1")
RUN_WRAPPER_gl="native"
RUN_ENV_gl=("MESA_EXTENSION_MAX_YEAR=1999" "__GL_ExtensionStringVersion=17700")

RUN_CMD_soft=("quake2.exe" "+set" "vid_ref" "soft" "+set" "vid_fullscreen" "1")
RUN_WRAPPER_soft="native"

_q2_find_subdir_ci() {
  local parent="$1" target="$2" d base
  shopt -s nullglob
  for d in "${parent}"/*; do
    [[ -d "$d" ]] || continue
    base="${d##*/}"
    if [[ "${base,,}" == "${target,,}" ]]; then
      shopt -u nullglob
      printf '%s\n' "$d"
      return 0
    fi
  done
  shopt -u nullglob
  return 1
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/Quake2.bin"
  local stage="${WINE_PREFIX}/.q2_cd_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting Quake II CD payload from ${img##*/}..." >&2
  extract_iso "$img" "$stage" Install

  local install_dir data_dir
  install_dir="$(_q2_find_subdir_ci "$stage" "Install" || true)"
  data_dir="$(_q2_find_subdir_ci "${install_dir:-$stage}" "Data" || true)"
  if [[ -z "$data_dir" ]]; then
    echo "Error: Install/Data directory missing inside ${img##*/}." >&2
    rm -rf -- "$stage"
    return 1
  fi

  merge_tree_ci "$data_dir" "$dest"

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local rar320="${PATCH_DIR}/Quake_2_320_patch.rar"
  local rar324="${PATCH_DIR}/Quake_2_324_patch.rar"
  local stage="${WINE_PREFIX}/.q2_patch_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  if [[ -f "$rar320" ]]; then
    echo "[glide-wine] Applying official Quake II v3.20 patch..." >&2
    extract_patch "$rar320" "${stage}/rar320"
    if [[ ! -f "${stage}/rar320/q2-3.20-x86-full-ctf.exe" ]]; then
      echo "Error: q2-3.20-x86-full-ctf.exe missing inside ${rar320##*/}." >&2
      rm -rf -- "$stage"
      return 1
    fi
    7z x -tzip -y "-o${stage}/v320" "${stage}/rar320/q2-3.20-x86-full-ctf.exe" >/dev/null
    merge_tree_ci "${stage}/v320" "$dest"
  else
    echo "Warning: Quake II v3.20 patch archive not found: ${rar320}" >&2
  fi

  if (( APPLY_PATCH_324 )); then
    if [[ -f "$rar324" ]]; then
      echo "[glide-wine] Applying optional Knightmare Quake II v3.24 patch..." >&2
      extract_patch "$rar324" "${stage}/rar324"
      if [[ -d "${stage}/rar324/quake2-3.24-win32" ]]; then
        merge_tree_ci "${stage}/rar324/quake2-3.24-win32" "$dest"
      fi
    else
      echo "Warning: Quake II v3.24 patch archive not found: ${rar324}" >&2
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}
