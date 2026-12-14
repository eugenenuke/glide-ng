# Slave Zero (1999, Accolade / Infogrames North America)
# GOG v5.7 DRM-free (preferred, unattended innoextract) with automatic Retail CD fallback.
# Uses Glide 3.x via 3dfx.dll -> glide3x.dll (plus native Direct3D via d3d.dll).

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Slave Zero"
WIN_GAME_DIR="Games/SlaveZero"

_GOG_EXE=""
for _cand in "${GAME_MEDIA_DIR}/gog"/setup_slave_zero_*.exe; do
  if [[ -f "$_cand" ]]; then
    _GOG_EXE="$_cand"
    break
  fi
done
unset _cand

if [[ -n "$_GOG_EXE" ]]; then
  CDIMG=""
  CD_METHOD="none"
else
  CDIMG="${GAME_MEDIA_DIR}/Slave Zero.iso"
  CD_METHOD="auto"
fi
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

DEFAULT_GAMESCOPE=""

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

BINARY_PATCHES=(
  "patches/cli-sti-fix.json|SlaveZero.exe"
)

INST_CMD=()
RUN_CMD=("SlaveZero.exe")

# Glide 3.x resolution variants (--variant=640|800|1024|1280|1600)
RUN_CMD_640=("SlaveZero.exe")
RUN_CMD_800=("SlaveZero.exe")
RUN_CMD_1024=("SlaveZero.exe")
RUN_CMD_1280=("SlaveZero.exe")
RUN_CMD_1600=("SlaveZero.exe")

# Native Direct3D comparison variant (--variant=d3d; uses d7vk if available, else WineD3D)
RUN_CMD_d3d=("SlaveZero.exe")
RUN_WRAPPER_d3d="native"
RUN_D3D_d3d="d7vk"

# GOG Settings launcher (--variant=settings)
RUN_CMD_settings=("Settings.exe")
RUN_WRAPPER_settings="native"

pre_run() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local ini="${root}/szOptions.ini"
  local hw="${root}/szHardware.ini"
  [[ -f "$ini" ]] || return 0
  [[ "${ACTIVE_VARIANT:-}" == "settings" ]] && return 0

  local w=1280 h=1024
  case "${ACTIVE_VARIANT:-}" in
    640)  w=640;  h=480  ;;
    800)  w=800;  h=600  ;;
    1024) w=1024; h=768  ;;
    1280) w=1280; h=1024 ;;
    1600) w=1600; h=1200 ;;
  esac

  if [[ "${ACTIVE_VARIANT:-}" == "d3d" ]]; then
    printf '[Main]\r\nNum Display Modes=1\r\n[Display 0]\r\nRenderer Name=d3d.dll\r\nDevice ID=DirectDraw HAL\r\nMenu Description=Direct3D\r\nDevice Index=0\r\nWidth=%d\r\nHeight=%d\r\nBpp=32\r\n' "$w" "$h" > "$hw"
    sed -i \
      -e 's|^Renderer DLL=.*|Renderer DLL=C:\\Games\\SlaveZero\\d3d.dll\r|' \
      -e 's|^Display Mode Wanted=.*|Display Mode Wanted=0\r|' \
      "$ini"
  else
    printf '[Main]\r\nNum Display Modes=1\r\n[Display 0]\r\nRenderer Name=3dfx.dll\r\nDevice ID=3dfx Glide Device Driver\r\nMenu Description=Glide\r\nDevice Index=0\r\nWidth=%d\r\nHeight=%d\r\nBpp=16\r\n' "$w" "$h" > "$hw"
    sed -i \
      -e 's|^Renderer DLL=.*|Renderer DLL=C:\\Games\\SlaveZero\\3dfx.dll\r|' \
      -e 's|^Display Mode Wanted=.*|Display Mode Wanted=0\r|' \
      "$ini"
  fi
}

post_install() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local stage="${WINE_PREFIX}/.slavezero_stage"

  rm -rf -- "$stage" "$root"
  mkdir -p "$root" "$stage"

  if [[ -n "$_GOG_EXE" ]]; then
    echo "[glide-wine] Unpacking GOG Slave Zero (v5.7) via innoextract..." >&2
    innoextract -s -d "$stage" "$_GOG_EXE"
    merge_tree_ci "${stage}/app" "$root"
    rm -f \
      "${root}/3DfxSpl.dll" "${root}/3DfxSpl2.dll" "${root}/3DfxSpl3.dll" \
      "${root}/nglide_config.exe" "${root}/nglide_readme.txt" "${root}/nGlideEULA.txt"
  else
    local iso="${GAME_MEDIA_DIR}/Slave Zero.iso"
    echo "[glide-wine] Extracting Retail Slave Zero CD GameData payload (7z)..." >&2
    7z x -y -o"$stage" "$iso" \
      setup/InstData/GameData/COMMON \
      setup/InstData/GameData/ENGLISH \
      setup/InstData/GameData/MUSIC \
      setup/InstData/GameData/SYSTEM >/dev/null
    for _sub in COMMON ENGLISH MUSIC SYSTEM; do
      [[ -d "${stage}/setup/InstData/GameData/${_sub}" ]] \
        && merge_tree_ci "${stage}/setup/InstData/GameData/${_sub}" "$root"
    done
    unset _sub
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$root"
  strip_glide_dlls "$root"

  # Normalize szOptions.ini paths to C:\Games\SlaveZero\
  local ini="${root}/szOptions.ini"
  if [[ -f "$ini" ]]; then
    sed -i \
      -e 's|C:\\CDROM\\|C:\\Games\\SlaveZero\\|g' \
      -e 's|^Gallery Zip Name=.*|Gallery Zip Name=C:\\Games\\SlaveZero\\data\\gallery.zip\r|' \
      -e 's|^Texture Zip Name=.*|Texture Zip Name=C:\\Games\\SlaveZero\\data\\textures.zip\r|' \
      -e 's|^Audio Zip Name=.*|Audio Zip Name=C:\\Games\\SlaveZero\\data\\audio.zip\r|' \
      -e 's|^Music Zip Name=.*|Music Zip Name=C:\\Games\\SlaveZero\\data\\music.zip\r|' \
      -e 's|^Dat Zip Name=.*|Dat Zip Name=C:\\Games\\SlaveZero\\data\\dat.zip\r|' \
      -e 's|^Use 3Deep=.*|Use 3Deep=0\r|' \
      -e 's|^Handle Alt-Tab=.*|Handle Alt-Tab=0\r|' \
      "$ini"
  fi
}
