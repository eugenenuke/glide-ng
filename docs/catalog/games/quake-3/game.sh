# Quake III Arena (1999, id Software) - glide-wine configuration
# Standalone 3dfxVGL.dll OpenGL 1.1 ICD -> glide3x.dll (Voodoo2 / Voodoo3 / Voodoo5)
# Retail v1.11 by default; set APPLY_PATCH_132=1 ./run.sh patch to upgrade to v1.32c.

GAME_MEDIA_DIR="${MEDIA_DIR}/Quake III"
WIN_GAME_DIR="Quake3"

CDIMG="${GAME_MEDIA_DIR}/Quake III Arena.iso"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"
VGL_DLL="${MEDIA_DIR}/Tools/VGL/3dfxVGL.dll"

APPLY_PATCH_132="${APPLY_PATCH_132:-0}"

# Gamescope scales cleanly, confines mouse, and avoids bare-desktop XWayland GDI 10Hz throttle on --sw.
DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear")

# Bind Vulkan directly to Q3A's main HWND so Gamescope WSI uses flip:true instead of
# returning VK_SUBOPTIMAL_KHR every frame on the owned overlay window.
GAME_ENV=("GLIDE_NG_WIN32_OVERLAY=0")

# 3dfxVGL.dll calls DirectDrawCreate() under its init CS; csmt=0 + renderer=no3d
# avoids a Wine wined3d loader-lock deadlock during wglCreateContext().
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKCU\Software\Wine\Direct3D|csmt|REG_DWORD|0'
  'HKCU\Software\Wine\Direct3D|renderer|REG_SZ|no3d'
)

INST_CMD=()
PATCH_CMD=()
# Pin r_mode 4 (800x600) to match DEFAULT_GAMESCOPE="800x600"; use --variant=640 or --variant=1024 for other modes.
RUN_CMD=("quake3.exe" "+set" "r_glDriver" "3dfxVGL" "+set" "r_mode" "4" "+set" "r_colorbits" "16" "+set" "r_fullscreen" "1" "+set" "com_introplayed" "1")

# Resolution overrides, timedemo, & native OpenGL baseline (--variant=NAME)
RUN_CMD_640=("quake3.exe" "+set" "r_glDriver" "3dfxVGL" "+set" "r_mode" "3" "+set" "r_colorbits" "16" "+set" "r_fullscreen" "1" "+set" "com_introplayed" "1")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("quake3.exe" "+set" "r_glDriver" "3dfxVGL" "+set" "r_mode" "4" "+set" "r_colorbits" "16" "+set" "r_fullscreen" "1" "+set" "com_introplayed" "1")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("quake3.exe" "+set" "r_glDriver" "3dfxVGL" "+set" "r_mode" "6" "+set" "r_colorbits" "16" "+set" "r_fullscreen" "1" "+set" "com_introplayed" "1")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_timedemo=("quake3.exe" "+set" "r_glDriver" "3dfxVGL" "+set" "r_mode" "4" "+set" "r_colorbits" "16" "+set" "r_fullscreen" "1" "+set" "com_introplayed" "1" "+set" "timedemo" "1" "+demo" "demo001")
RUN_GAMESCOPE_timedemo="800x600"
RUN_ENV_timedemo=("GLIDE_NG_WIN32_OVERLAY=0" "GLIDE_NG_HUD=fps,position=tr" "GLIDE_NG_VSYNC=0" "GLIDE_NG_MAX_FPS=0")

RUN_CMD_gl=("quake3.exe" "+set" "r_glDriver" "opengl32" "+set" "r_fullscreen" "1" "+set" "com_introplayed" "1")
RUN_WRAPPER_gl="native"
RUN_ENV_gl=("MESA_EXTENSION_MAX_YEAR=2000" "__GL_ExtensionStringVersion=17700")

pre_run() {
  [[ -n "${RUNNER_WINE:-}" && -x "$RUNNER_WINE" ]] || return 0
  local wine_env=("WINEPREFIX=${WINE_PREFIX}")
  [[ -n "${RUNNER_WINESERVER:-}" ]] && wine_env+=("WINESERVER=${RUNNER_WINESERVER}")
  if [[ "${ACTIVE_VARIANT:-}" == "gl" ]]; then
    env "${wine_env[@]}" "$RUNNER_WINE" reg delete 'HKCU\Software\Wine\Direct3D' /v renderer /f >/dev/null 2>&1 || true
  else
    env "${wine_env[@]}" "$RUNNER_WINE" reg add 'HKCU\Software\Wine\Direct3D' /v csmt /t REG_DWORD /d 0 /f >/dev/null 2>&1 || true
    env "${wine_env[@]}" "$RUNNER_WINE" reg add 'HKCU\Software\Wine\Direct3D' /v renderer /t REG_SZ /d no3d /f >/dev/null 2>&1 || true
  fi
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local iso="${GAME_MEDIA_DIR}/Quake III Arena.iso"
  local stage="${WINE_PREFIX}/.q3_iso_stage"

  if [[ ! -f "$VGL_DLL" ]]; then
    echo "Error: standalone 3dfxVGL.dll not found: ${VGL_DLL}" >&2
    return 1
  fi

  rm -rf -- "$stage"
  mkdir -p "$dest" "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting Quake III Arena from ${iso##*/}..." >&2
  extract_iso "$iso" "$stage" QUAKE3

  local q3_root=""
  if [[ -d "${stage}/QUAKE3" ]]; then
    q3_root="${stage}/QUAKE3"
  elif [[ -d "${stage}/quake3" ]]; then
    q3_root="${stage}/quake3"
  else
    echo "Error: QUAKE3/ payload missing after extracting ${iso##*/}." >&2
    rm -rf -- "$stage"
    return 1
  fi

  cp -f -- "${q3_root}/quake3.exe" "${dest}/quake3.exe" 2>/dev/null || \
    cp -f -- "${q3_root}/QUAKE3.EXE" "${dest}/quake3.exe"
  if [[ -d "${q3_root}/baseq3" ]]; then
    merge_tree_ci "${q3_root}/baseq3" "${dest}/baseq3"
  elif [[ -d "${q3_root}/BASEQ3" ]]; then
    merge_tree_ci "${q3_root}/BASEQ3" "${dest}/baseq3"
  fi

  cp -f -- "$VGL_DLL" "${dest}/3dfxVGL.dll"

  if [[ -f "${dest}/baseq3/q3config.cfg" ]]; then
    sed -i 's/seta r_mode "3"/seta r_mode "4"/' "${dest}/baseq3/q3config.cfg"
  fi

  if [[ -f "${GAME_MEDIA_DIR}/sn.txt" ]]; then
    python3 - "${GAME_MEDIA_DIR}/sn.txt" "${dest}/baseq3/q3key" "${dest}/baseq3/q3config.cfg" <<'PY'
import os, re, sys
raw = open(sys.argv[1], "r", encoding="latin-1").readline()
key = re.sub(r"[^A-Za-z0-9]", "", raw).lower()[:16]
if len(key) == 16:
    # v1.17+/v1.32c reads baseq3/q3key (16-char key + 2-hex-char CRC-16)
    if not os.path.exists(sys.argv[2]):
        crc = 0
        for ch in key:
            crc ^= ord(ch)
            for _ in range(8):
                crc = ((crc >> 1) ^ 0xA001) if (crc & 1) else (crc >> 1)
        with open(sys.argv[2], "w", encoding="ascii", newline="\n") as fw:
            fw.write(f"{key}{crc & 0xFF:02x}\n// generated by quake, do not modify\n")
    # Retail v1.11 reads seta cl_cdkey from baseq3/q3config.cfg
    cfg_path = sys.argv[3]
    lines = open(cfg_path, "r", encoding="latin-1").read().splitlines() if os.path.exists(cfg_path) else []
    out, replaced = [], False
    for line in lines:
        if line.strip().lower().startswith("seta cl_cdkey"):
            out.append(f'seta cl_cdkey "{key}"')
            replaced = True
        else:
            out.append(line)
    if not replaced:
        out.append(f'seta cl_cdkey "{key}"')
    with open(cfg_path, "w", encoding="latin-1", newline="\n") as fw:
        fw.write("\n".join(out) + "\n")
PY
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local rar132="${PATCH_DIR}/Quake_3_Arena_132_patch.rar"
  local rar132c="${PATCH_DIR}/Quake_3_Arena_132_to_132c_Patch.rar"
  local stage="${WINE_PREFIX}/.q3_patch_stage"

  (( APPLY_PATCH_132 )) || return 0

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  if [[ -f "$rar132" ]]; then
    extract_patch "$rar132" "${stage}/132"
    if [[ -f "${stage}/132/q3pointrelease_132.exe" ]]; then
      echo "[glide-wine] Launching Quake III 1.32 Point Release (install to C:\\Quake3)..." >&2
      (
        cd "$dest"
        env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
          "$RUNNER_WINE" "${stage}/132/q3pointrelease_132.exe"
      )
    fi
  fi

  if [[ -f "$rar132c" ]]; then
    echo "[glide-wine] Overlaying Quake III v1.32c binaries..." >&2
    extract_patch "$rar132c" "${stage}/132c"
    if [[ -f "${stage}/132c/quake3-1.32c.zip" ]]; then
      7z x -tzip -y "-o${stage}/132c_out" "${stage}/132c/quake3-1.32c.zip" >/dev/null
      if [[ -d "${stage}/132c_out/Quake III Arena 1.32c/win32" ]]; then
        merge_tree_ci "${stage}/132c_out/Quake III Arena 1.32c/win32" "$dest"
      elif [[ -d "${stage}/132c_out/Quake III Arena 1.32c/windows" ]]; then
        merge_tree_ci "${stage}/132c_out/Quake III Arena 1.32c/windows" "$dest"
      else
        merge_tree_ci "${stage}/132c_out" "$dest"
      fi
    fi
  fi

  [[ -f "$VGL_DLL" ]] && cp -f -- "$VGL_DLL" "${dest}/3dfxVGL.dll"
  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}
