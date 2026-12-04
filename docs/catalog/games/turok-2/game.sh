# Turok 2: Seeds of Evil (1999, Acclaim / Iguana Entertainment) - glide-wine configuration
# Glide 3.x (Turok2.exe / Turok2MP.exe + Video_3DFx.dll -> glide3x.dll, 800x600 / 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Turok 2"
WIN_GAME_DIR="Turok2"
RUN_CMD=("Turok2.exe")

DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Turok 2.mds"
CD_METHOD="auto"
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
RUN_CMD_mp=("Turok2MP.exe")

RUN_CMD_640=("Turok2.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("Turok2.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("Turok2.exe")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_1280=("Turok2.exe")
RUN_GAMESCOPE_1280="1280x1024"

RUN_CMD_1600=("Turok2.exe")
RUN_GAMESCOPE_1600="1600x1200"

# === Lifecycle Hooks ==========================================================
pre_run() {
  # Clear cached GR_HARDWARE string in data/config.ned so switching between
  # Vulkan/OpenGL/Software or card models auto-detects cleanly without losing
  # turok2.ini video/audio settings or data/default.key bindings.
  local cfg="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/data/config.ned"
  [[ -d "$(dirname "$cfg")" ]] && : > "$cfg"
}
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local cd_root="${CDDIR:-}"
  if [[ -z "$cd_root" || ! -d "$cd_root" ]]; then
    echo "Error: Turok 2 CD is not mounted (CDDIR empty); cannot unpack data1.cab." >&2
    return 1
  fi
  if ! command -v unshield >/dev/null 2>&1; then
    echo "Error: 'unshield' is required to unpack Turok 2 data1.cab." >&2
    return 1
  fi
  local cab
  cab="$(find "$cd_root" -maxdepth 1 -iname 'data1.cab' -type f | head -n 1 || true)"
  if [[ -z "$cab" ]]; then
    echo "Error: data1.cab not found on mounted CD (${cd_root})." >&2
    return 1
  fi

  local stage
  stage="$(mktemp -d)"
  echo "[glide-wine] Unpacking Turok 2 data1.cab -> ${dest}..." >&2
  unshield -d "$stage" x "$cab" >/dev/null

  mkdir -p "${dest}/data" "${dest}/HiRes" "${dest}/Taunts"
  local g
  for g in "Common_Files" "MP_Program_Files"; do
    [[ -d "${stage}/${g}" ]] && cp -a "${stage}/${g}/." "${dest}/"
  done
  for g in "Data" "SP_Data" "MP_Data" "SP_Levels" "MP_Levels" "MP_Taunts" "DFT_Files" "JDF_Files" "Sounds"; do
    [[ -d "${stage}/${g}" ]] && cp -a "${stage}/${g}/." "${dest}/data/"
  done
  [[ -d "${stage}/HiRes_Textures" ]] && cp -a "${stage}/HiRes_Textures/." "${dest}/HiRes/"
  [[ -d "${stage}/Taunts" ]] && cp -a "${stage}/Taunts/." "${dest}/Taunts/"

  local securom_dir
  securom_dir="$(find "$cd_root" -maxdepth 1 -iname 'SecuROM' -type d | head -n 1 || true)"
  if [[ -n "$securom_dir" ]]; then
    cp -a "${securom_dir}/." "${dest}/"
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || return 0

  local stage
  stage="$(mktemp -d)"

  # 1. Official v1.04 multiplayer patch (Turok2MPPatch104.exe)
  local rar104="${PATCH_DIR}/Turok_2_Seeds_of_Evil_104_patch.rar"
  if [[ -f "$rar104" ]]; then
    mkdir -p "${stage}/p104"
    extract_patch "$rar104" "${stage}/p104"
    local patcher
    patcher="$(find "${stage}/p104" -maxdepth 2 -iname '*.exe' | head -n 1 || true)"
    if [[ -n "$patcher" ]]; then
      echo "[glide-wine] Launching Turok 2 v1.04 patcher..." >&2
      (
        cd "$dest"
        env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
          "$RUNNER_WINE" "$patcher"
      )
    fi
  fi

  # 2. SecuROM-free alternative Turok2.exe (SecuROM Cms16.dll hangs on Wine wow64 LDT stub)
  local rar_alt="${PATCH_DIR}/Turok_2_Seeds_of_Evil_alternative_exe.rar"
  if [[ -f "$rar_alt" ]]; then
    mkdir -p "${stage}/alt"
    extract_patch "$rar_alt" "${stage}/alt"
    local alt_exe
    alt_exe="$(find "${stage}/alt" -maxdepth 3 -iname 'Turok2.exe' -type f | head -n 1 || true)"
    if [[ -n "$alt_exe" ]]; then
      cp -f "$alt_exe" "${dest}/Turok2.exe"
      echo "[glide-wine] Installed SecuROM-free Turok2.exe from $(basename "$rar_alt")." >&2
    fi
  fi

  # 3. Optional Sound Patch v2.1 (Video_MM.dll)
  local rar_snd="${PATCH_DIR}/Turok_2_Seeds_of_Evil_Sound_Patch_2_1.rar"
  if [[ -f "$rar_snd" ]]; then
    mkdir -p "${stage}/snd"
    extract_patch "$rar_snd" "${stage}/snd"
    local vmm
    vmm="$(find "${stage}/snd" -maxdepth 3 -iname 'Video_MM.dll' -type f | head -n 1 || true)"
    if [[ -n "$vmm" ]]; then
      cp -f "$vmm" "${dest}/Video_MM.dll"
      echo "[glide-wine] Installed Video_MM.dll from $(basename "$rar_snd")." >&2
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  strip_glide_dlls -r "$dest"
}
