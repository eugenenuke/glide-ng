# Motorhead (1998, Digital Illusions / Gremlin) - glide-wine configuration
# Glide 2.x (motor.exe -> glide2x.dll, 800x600 on Voodoo2 / 640x480 on Voodoo1)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Motorhead"
WIN_GAME_DIR="Motorhead"
RUN_CMD=("motor.exe")

DEFAULT_DDRAW="cnc-ddraw"
DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Motorhead.ccd"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Both disc SETUP.EXE (D:\mhead\Motor\disk1\SETUP.EXE) and mhp30.exe's SETUP.EXE
# are 16-bit Win16 InstallShield 5 stubs that fail under pure-WoW64 Wine 10.
# Unpack their data1.cab archives natively via unshield in post_install/post_patch.
INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
# Keep Wine Direct3D at its default OpenGL renderer (do NOT set renderer=no3d
# or vulkan — 640x400x8 DirectDraw menu requires Wine's default gl path).
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\SOFTWARE\Digital Illusions\Motorhead|CdDir|REG_SZ|D:'
  'HKLM\SOFTWARE\Digital Illusions\Motorhead|InstallDir|REG_SZ|C:\Motorhead'
  'HKLM\SOFTWARE\Digital Illusions\Motorhead|Executable|REG_SZ|motor.exe'
  'HKLM\SOFTWARE\Digital Illusions\Motorhead|Revision|REG_SZ|9'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_800=("motor.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_640=("motor.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_d3d=("motor.exe")
RUN_WRAPPER_d3d="native"
RUN_DLL_d3d=("glide2x=d")

# === Lifecycle Hooks ==========================================================
_mh_is_oem_edition() {
  local dest="$1"
  if [[ -f "${dest}/motor.exe" ]] && grep -aqF 'mhead\movies\movies.pak' "${dest}/motor.exe"; then
    return 0
  fi
  if [[ -n "${CDDIR:-}" && -d "${CDDIR}/mhead/Movies" ]]; then
    return 0
  fi
  return 1
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local cab="" stage=""
  mkdir -p "$dest"

  # Locate InstallShield 5 data1.cab on mounted CD (OEM or Retail layout).
  if [[ -n "${CDDIR:-}" ]]; then
    cab="$(find "$CDDIR" -maxdepth 4 -iname 'data1.cab' -type f 2>/dev/null | head -n 1 || true)"
  fi

  stage="$(mktemp -d)"

  if [[ -z "$cab" ]]; then
    local img="${GAME_MEDIA_DIR}/Motorhead.img"
    if [[ ! -f "$img" ]]; then
      rm -rf -- "$stage"
      echo "Error: data1.cab not found on CD and fallback image missing: $img" >&2
      return 1
    fi
    extract_iso "$img" "${stage}/disc" "mhead/Motor/disk1" "Motor/disk1" "disk1"
    cab="$(find "${stage}/disc" -iname 'data1.cab' -type f 2>/dev/null | head -n 1 || true)"
  fi

  if [[ -z "$cab" || ! -f "$cab" ]]; then
    rm -rf -- "$stage"
    echo "Error: could not locate Motorhead InstallShield data1.cab." >&2
    return 1
  fi

  if ! command -v unshield >/dev/null 2>&1; then
    rm -rf -- "$stage"
    echo "Error: 'unshield' is required to unpack ${cab}." >&2
    return 1
  fi

  echo "[glide-wine] Extracting base InstallShield cabinet (${cab})..." >&2
  mkdir -p "${stage}/cab"
  if ! unshield -d "${stage}/cab" x "$cab" >/dev/null; then
    rm -rf -- "$stage"
    return 1
  fi

  if [[ -d "${stage}/cab/Data" ]]; then
    merge_tree_ci "${stage}/cab/Data" "$dest"
  fi
  if [[ -f "${stage}/cab/Program_Executable_Files/motor.exe" ]]; then
    cp -f "${stage}/cab/Program_Executable_Files/motor.exe" "${dest}/motor.exe"
  fi
  if [[ -f "${stage}/cab/Spawned/motorm.exe" ]]; then
    cp -f "${stage}/cab/Spawned/motorm.exe" "${dest}/motorm.exe"
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  strip_glide_dlls -r "$dest"
  echo "[glide-wine] Base Motorhead files installed to ${dest}." >&2
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || { echo "Error: game not installed in ${dest}; run './run.sh install' first." >&2; return 1; }

  local is_oem=0
  _mh_is_oem_edition "$dest" && is_oem=1

  local stage
  stage="$(mktemp -d)"

  # 1. Official v3.0 patch (Motorhead_patch.rar -> mhp30.exe -> /disk1/data1.cab)
  local rar_p30="${PATCH_DIR}/Motorhead_patch.rar"
  if [[ -f "$rar_p30" ]]; then
    echo "[glide-wine] Extracting official v3.0 patch (${rar_p30})..." >&2
    mkdir -p "${stage}/p30_rar" "${stage}/p30_sfx" "${stage}/p30_cab"
    extract_patch "$rar_p30" "${stage}/p30_rar"
    local sfx
    sfx="$(find "${stage}/p30_rar" -iname 'mhp30.exe' -type f | head -n 1 || true)"
    if [[ -n "$sfx" ]]; then
      7z x -y "-o${stage}/p30_sfx" "$sfx" >/dev/null
      local p30_cab
      p30_cab="$(find "${stage}/p30_sfx" -iname 'data1.cab' -type f | head -n 1 || true)"
      if [[ -n "$p30_cab" ]]; then
        unshield -d "${stage}/p30_cab" x "$p30_cab" >/dev/null
        [[ -d "${stage}/p30_cab/Data" ]] && merge_tree_ci "${stage}/p30_cab/Data" "$dest"
        # Critical Track3 Packed remaps (case-insensitive merge into Tracks/track3/Packed)
        [[ -d "${stage}/p30_cab/DataNoDiamond" ]] && merge_tree_ci "${stage}/p30_cab/DataNoDiamond" "$dest"
        [[ -d "${stage}/p30_cab/Game_Misc" ]] && merge_tree_ci "${stage}/p30_cab/Game_Misc" "$dest"

        if (( is_oem )) && [[ -f "${stage}/p30_cab/CreativeLabs/motor.exe" ]]; then
          cp -f "${stage}/p30_cab/CreativeLabs/motor.exe" "${dest}/motor.exe"
          [[ -f "${stage}/p30_cab/CreativeLabs_Spawned/motorm.exe" ]] && \
            cp -f "${stage}/p30_cab/CreativeLabs_Spawned/motorm.exe" "${dest}/motorm.exe"
          echo "[glide-wine] Applied v3.0 OEM patch (a3.0, mhead\\movies\\movies.pak)." >&2
        elif [[ -f "${stage}/p30_cab/Program_Executable_Files/motor.exe" ]]; then
          cp -f "${stage}/p30_cab/Program_Executable_Files/motor.exe" "${dest}/motor.exe"
          [[ -f "${stage}/p30_cab/Spawned/motorm.exe" ]] && \
            cp -f "${stage}/p30_cab/Spawned/motorm.exe" "${dest}/motorm.exe"
          echo "[glide-wine] Applied v3.0 Retail patch (p3.0, movies\\movies.pak)." >&2
        fi
      fi
    fi
  fi

  # 2. Optional p3.1 / a3.1 executable upgrade from Motorhead_Modern_OS_Installer.rar
  #    Extracts ONLY the matching 3.1 motor.exe (never dgVoodoo2 or IndirectSound DLLs).
  local rar_modern="${PATCH_DIR}/Motorhead_Modern_OS_Installer.rar"
  if [[ -f "$rar_modern" ]]; then
    mkdir -p "${stage}/modern_rar" "${stage}/modern_exe"
    extract_patch "$rar_modern" "${stage}/modern_rar"
    local mh_setup
    mh_setup="$(find "${stage}/modern_rar" -iname 'MH_setup.exe' -type f | head -n 1 || true)"
    if [[ -n "$mh_setup" ]]; then
      7z x -aou -y "-o${stage}/modern_exe" "$mh_setup" motor.exe >/dev/null 2>&1 || true
      local cand="" chosen=""
      for cand in "${stage}/modern_exe"/motor*.exe; do
        [[ -f "$cand" ]] || continue
        if (( is_oem )); then
          if grep -aqF 'mhead\movies\movies.pak' "$cand" && grep -aqF 'a3.1' "$cand"; then
            chosen="$cand"
            break
          fi
        else
          if grep -aqF 'p3.1' "$cand" && ! grep -aqF 'mhead\movies\movies.pak' "$cand"; then
            chosen="$cand"
            break
          fi
        fi
      done
      if [[ -n "$chosen" ]]; then
        cp -f "$chosen" "${dest}/motor.exe"
        if (( is_oem )); then
          echo "[glide-wine] Upgraded motor.exe to a3.1 (CreativeLabs OEM disc layout)." >&2
        else
          echo "[glide-wine] Upgraded motor.exe to p3.1 (European Retail disc layout)." >&2
        fi
      fi
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  strip_glide_dlls -r "$dest"
}
