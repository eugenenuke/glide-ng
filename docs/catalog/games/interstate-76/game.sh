# Interstate '76 Gold Edition (1997/1998, Activision) - glide-wine configuration
# Retail CD1 + CD2 + Official Gold 1.2 Accelerated (i76gpat16.exe) + UCyborg AiO v1.05
# Note: If testing --backend=opengl_es (WGL) under Wine, set HKCU\Software\Wine\Direct3D|renderer=no3d.

GAME_MEDIA_DIR="${MEDIA_DIR}/Interstate 76"
WIN_GAME_DIR="I76"

# Mounts CD2 via CDEmu on D: (label I76_CD2 + Red Book funk soundtrack on tracks 2-17).
CDIMG="${GAME_MEDIA_DIR}/I76_DISK2.mds"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Gamescope scales 640x480 cleanly, confines cursor, and avoids XWayland GDI 10Hz throttle on --sw.
DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKLM\Software\Wine\Drives|e:|REG_SZ|cdrom'
  'HKLM\Software\Activision\Interstate '\''76|InstallPath|REG_SZ|C:\I76'
  'HKLM\Software\Activision\Interstate '\''76\1.0|InstallPath|REG_SZ|C:\I76'
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\I76.EXE|@|REG_SZ|C:\I76\I76.EXE'
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\I76.EXE|Path|REG_SZ|C:\I76'
)

INST_CMD=()
PATCH_CMD=()
RUN_CMD=("I76.EXE" "/glide")

# Native 8-bit CPU software baseline (--variant=soft)
RUN_CMD_soft=("I76.EXE")
RUN_WRAPPER_soft="native"

_i76_find_file_ci() {
  local dir="$1" target="$2" f base
  shopt -s nullglob
  for f in "${dir}"/*; do
    [[ -f "$f" ]] || continue
    base="${f##*/}"
    if [[ "${base,,}" == "${target,,}" ]]; then
      shopt -u nullglob
      printf '%s\n' "$f"
      return 0
    fi
  done
  shopt -u nullglob
  return 1
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local cd1="${GAME_MEDIA_DIR}/I76_DISK1.iso"
  local cd2="${GAME_MEDIA_DIR}/I76_DISK2.mdf"
  local stage2="${WINE_PREFIX}/.i76_cd2_stage"

  rm -rf -- "$stage2"
  mkdir -p "$dest" "$stage2"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting Interstate '76 CD1 payload from ${cd1##*/}..." >&2
  extract_iso "$cd1" "$dest" \
    ADDON ANETDLL.DLL BASE6X7.FNT BASE6X74.FNT BASE6X76.FNT BUILDER \
    CUTSCENE DATABASE.MW2 DLL DSETUP.DLL dsetup16.dll dsetup32.dll \
    GAMEKEY.DEF GAMEKEY.MAP GET3D.DLL GETINFO.DLL \
    HELP.CNT HELP.EXE HELP.GID HELP.HLP \
    I76.EXE I76.ZFS I76CAR.DEF I76MAX.ZIX I76MIN.ZIX I76SHELL.DLL \
    ICON.ICO INPUT.DEF INPUT.MAP INTERNET.LST JOYSTICK.MAP KEYBOARD.MAP \
    LEE_____.TTF LOADGAME.PCX LOADSCR.PCX Manual MISSIONS \
    MOVIE.EXE MUSIC.WAV NOPENCIL.CUR PENCIL.CUR PRODUCT.INI \
    README.TXT SMACKW32.DLL SP256 SPLASH.EXE VIDDLL.DLL

  chmod -R u+w -- "$dest"

  local max_zix=""
  max_zix="$(_i76_find_file_ci "$dest" "I76MAX.ZIX" || true)"
  if [[ -n "$max_zix" ]]; then
    cp -f -- "$max_zix" "${dest}/I76.ZIX"
  else
    echo "Warning: I76MAX.ZIX missing after CD1 extraction." >&2
  fi

  echo "[glide-wine] Extracting CD2 CUTSCENE and MISSIONS from ${cd2##*/}..." >&2
  extract_iso "$cd2" "$stage2" CUTSCENE MISSIONS
  merge_tree_ci "$stage2" "$dest"

  # Keep CD1 volume label (I76_DISK1) available on E: while CDEmu mounts CD2 on D:.
  setup_fake_cd "$WINE_PREFIX" "e" "$dest" "I76_DISK1"

  rm -rf -- "$stage2"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local gold_rar="${PATCH_DIR}/Interstete_76_patches.rar"
  local aio_rar="${PATCH_DIR}/Interstate_76_Patch_105.rar"
  local stage="${WINE_PREFIX}/.i76_patch_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  # Stage 1: Gold 1.2 Accelerated RTPatch upgrade (adds ZGLIDE.DLL / Gold 1.2 assets).
  local zglide=""
  zglide="$(_i76_find_file_ci "$dest" "ZGLIDE.DLL" || true)"
  if [[ -z "$zglide" ]]; then
    if [[ ! -f "$gold_rar" ]]; then
      echo "Error: Gold 1.2 patch archive not found: ${gold_rar}" >&2
      rm -rf -- "$stage"
      return 1
    fi
    extract_patch "$gold_rar" "${stage}/gold"
    if [[ ! -f "${stage}/gold/Interstate76patches/i76gpat16.exe" ]]; then
      echo "Error: i76gpat16.exe missing inside ${gold_rar##*/}." >&2
      rm -rf -- "$stage"
      return 1
    fi
    echo "[glide-wine] Launching Interstate '76 Gold 1.2 Accelerated patcher (i76gpat16.exe; confirm C:\\I76)..." >&2
    (
      cd "$dest"
      env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
        "$RUNNER_WINE" "${stage}/gold/Interstate76patches/i76gpat16.exe"
    )
    zglide="$(_i76_find_file_ci "$dest" "ZGLIDE.DLL" || true)"
    if [[ -z "$zglide" ]]; then
      echo "Error: ZGLIDE.DLL missing after Gold 1.2 patcher; aborting UCyborg overlay." >&2
      rm -rf -- "$stage"
      return 1
    fi
  fi

  # Stage 2: UCyborg AiO v1.05 (20 FPS physics limiter, >2 GB RAM fix, netcode).
  if [[ -f "$aio_rar" ]]; then
    echo "[glide-wine] Applying UCyborg AiO v1.05 patch..." >&2
    extract_patch "$aio_rar" "${stage}/aio"
    if [[ -d "${stage}/aio/Interstate76" ]]; then
      merge_tree_ci "${stage}/aio/Interstate76" "$dest"
    fi
  else
    echo "Warning: UCyborg AiO patch archive not found: ${aio_rar}" >&2
  fi

  setup_fake_cd "$WINE_PREFIX" "e" "$dest" "I76_DISK1"
  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}
