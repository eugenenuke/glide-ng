# Quake / GLQuake (1996/1997, id Software) - glide-wine configuration
# Retail WinQuake CD + Aug 1997 Voodoo Graphics (SST-1) MiniGL (OPENGL32.DLL -> glide2x.dll)
# Requires card_model = VoodooGraphics (set in catalog glide-ng.ini / glide-ng.hq.ini).
# Note: opengl_es (WGL) cannot wrap app-local opengl32.dll; use Vulkan (--vk) or Software (--sw).

GAME_MEDIA_DIR="${MEDIA_DIR}/Quake"
WIN_GAME_DIR="Quake"

# Mixed-mode CD carries NIN Red Book CD audio on tracks 02-11.
CDIMG="${GAME_MEDIA_DIR}/Winquake.cue"

# Force Wine to load the app-local 3dfx MiniGL opengl32.dll instead of system OpenGL.
DLL_OVERRIDES=("opengl32=n")

# Gamescope scales cleanly to fullscreen and confines mouse cursor.
DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

INST_CMD=()
RUN_CMD=("GLQUAKE.EXE" "-width" "640" "-height" "480")

# Higher resolutions (auto-switch to 12 MB Voodoo2: 4 MB FBI + 4 MB/TMU),
# no-CD audio, & comparison baselines (--variant=NAME)
RUN_CMD_800=("GLQUAKE.EXE" "-width" "800" "-height" "600")
RUN_GAMESCOPE_800="800x600"
RUN_ENV_800=("GLIDE_NG_CARD_MODEL=Voodoo2" "GLIDE_NG_FBI_MEM_MB=4" "GLIDE_NG_TMU_MEM_MB=4")

RUN_CMD_1024=("GLQUAKE.EXE" "-width" "1024" "-height" "768")
RUN_GAMESCOPE_1024="1024x768"
RUN_ENV_1024=("GLIDE_NG_CARD_MODEL=Voodoo2" "GLIDE_NG_FBI_MEM_MB=4" "GLIDE_NG_TMU_MEM_MB=4")

RUN_CMD_nocd=("GLQUAKE.EXE" "-width" "640" "-height" "480" "-nocdaudio")
RUN_CMD_timedemo=("GLQUAKE.EXE" "-width" "640" "-height" "480" "-nocdaudio" "+timedemo" "demo1")
RUN_ENV_timedemo=("GLIDE_NG_HUD=fps,position=tr" "GLIDE_NG_VSYNC=0" "GLIDE_NG_MAX_FPS=0")

RUN_CMD_gl=("GLQUAKE.EXE" "-width" "640" "-height" "480" "-nocdaudio")
RUN_WRAPPER_gl="native"
RUN_DLL_gl=("opengl32=b")
RUN_ENV_gl=("MESA_EXTENSION_MAX_YEAR=1998" "__GL_ExtensionStringVersion=17700")

RUN_CMD_winquake=("Winquake.exe")
RUN_WRAPPER_winquake="native"

_quake_find_subdir_ci() {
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
  local img="${GAME_MEDIA_DIR}/Winquake.bin"
  local stage="${WINE_PREFIX}/.q1_cd_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting WinQuake CD payload from ${img##*/}..." >&2
  extract_iso "$img" "$stage" Setup

  local setup_dir data_dir id1_dir ogl_dir
  setup_dir="$(_quake_find_subdir_ci "$stage" "Setup" || true)"
  data_dir="$(_quake_find_subdir_ci "${setup_dir:-$stage}" "Data" || true)"
  id1_dir="$(_quake_find_subdir_ci "${setup_dir:-$stage}" "ID1" || true)"
  ogl_dir="$(_quake_find_subdir_ci "${setup_dir:-$stage}" "OpenGL" || true)"

  if [[ -z "$data_dir" || -z "$id1_dir" || -z "$ogl_dir" ]]; then
    echo "Error: expected Setup/{Data,ID1,OpenGL} directories inside ${img##*/}." >&2
    rm -rf -- "$stage"
    return 1
  fi

  merge_tree_ci "$data_dir" "$dest"
  merge_tree_ci "$id1_dir" "${dest}/id1"
  merge_tree_ci "$ogl_dir" "$dest"
  mkdir -p "${dest}/id1/glquake"

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local glq_patch="${GAME_MEDIA_DIR}/patches/glq1114.exe"
  local stage="${WINE_PREFIX}/.glq1114_stage"

  [[ -f "$glq_patch" ]] || return 0
  rm -rf -- "$stage"
  mkdir -p "${stage}/exe" "${stage}/ogl" "$dest"

  echo "[glide-wine] Extracting GLQuake v0.97 + MiniGL from ${glq_patch##*/}..." >&2
  7z e -y -tPE "-o${stage}" "$glq_patch" .rsrc/DLL/GLQUAKE.EXE .rsrc/DLL/OPENGL32.DLL >/dev/null
  7z e -y -tMsLZ "-o${stage}/exe" "${stage}/GLQUAKE.EXE" >/dev/null
  7z e -y -tMsLZ "-o${stage}/ogl" "${stage}/OPENGL32.DLL" >/dev/null

  [[ -f "${dest}/GLQUAKE.EXE" && ! -f "${dest}/GLQUAKE.EXE.095" ]] && \
    cp -f -- "${dest}/GLQUAKE.EXE" "${dest}/GLQUAKE.EXE.095"
  [[ -f "${dest}/OPENGL32.DLL" && ! -f "${dest}/OPENGL32.DLL.1997" ]] && \
    cp -f -- "${dest}/OPENGL32.DLL" "${dest}/OPENGL32.DLL.1997"
  cp -f -- "${stage}/exe"/* "${dest}/GLQUAKE.EXE"
  cp -f -- "${stage}/ogl"/* "${dest}/OPENGL32.DLL"

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}
