# Need for Speed III: Hot Pursuit (1998, EA Canada) - glide-wine configuration

GAME_MEDIA_DIR="${MEDIA_DIR}/Need for Speed III"
WIN_GAME_DIR="NFS3"

# Uses .cd_drive -> D: symlink directory with .windows-label=NFS3 for CD audio/movies.
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Single-core CPU affinity avoids legacy FMV / timing races on multi-core hosts.
CPU_AFFINITY="0"

# Isolate X11 fullscreen via gamescope (confines cursor, prevents Alt+Tab crash);
# 1024x768 matches Voodoo2's max Glide 2.x resolution. Pass --gamescope=off / --no-gamescope to bypass.
DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear")

# Upstream Wine Bug 54807 workaround (replaces TerminateThread in CDSTREAM teardown with bounded WaitForSingleObject).
BINARY_PATCHES=("nfs3-hot-pursuit/cdstream-noterm")

# Bonus cars options (override via env, e.g.: INSTALL_OFFICIAL_CARS=1 ./run.sh patch)
#  - INSTALL_BONUS_CARS=1    : installs 3 regional edition bonus cars (Falcon GT, HSV VT GTS, Indy Pace Car)
#  - INSTALL_OFFICIAL_CARS=1 : runs the 4 official EA add-on car + showcase .exe installers under Wine
# Additional custom cars can be unpacked directly into drive_c/NFS3/ matching gamedata/carmodel/<ID>/ + fedata/art/showcase/.
INSTALL_BONUS_CARS="${INSTALL_BONUS_CARS:-1}"
INSTALL_OFFICIAL_CARS="${INSTALL_OFFICIAL_CARS:-0}"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKLM\Software\Electronic Arts\Need For Speed III|DisplayName|REG_SZ|Need For Speed III'
  'HKLM\Software\Electronic Arts\Need For Speed III|Language|REG_SZ|English'
  'HKLM\Software\Electronic Arts\Need For Speed III|Group|REG_SZ|3Dfx'
  'HKLM\Software\Electronic Arts\Need For Speed III|Thrash Driver|REG_SZ|voodoo2'
  'HKLM\Software\Electronic Arts\Need For Speed III|3D Device Description|REG_SZ|3Dfx Voodoo2'
  'HKLM\Software\Electronic Arts\Need For Speed III|D3D Device|REG_DWORD|0'
  'HKLM\Software\Electronic Arts\Need For Speed III|Hardware Acceleration|REG_DWORD|1'
  'HKLM\Software\Electronic Arts\Need For Speed III|Triple Buffer|REG_DWORD|0'
  # Required by official EA add-on car self-extracting installers (456g_e.exe, jxkr_e.exe, ...)
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\nfs3.exe|@|REG_SZ|C:\NFS3\nfs3.exe'
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\nfs3.exe|Path|REG_SZ|C:\NFS3'
)

INST_CMD=()
PATCH_CMD=()
RUN_CMD=("nfs3.exe" "-voodoo2")

# Resolution gamescope variants (--variant=640|800|1024; select matching mode in-game)
RUN_CMD_640=("nfs3.exe" "-voodoo2")
RUN_GAMESCOPE_640="640x480"
RUN_CMD_800=("nfs3.exe" "-voodoo2")
RUN_GAMESCOPE_800="800x600"
RUN_CMD_1024=("nfs3.exe" "-voodoo2")
RUN_GAMESCOPE_1024="1024x768"

# Driver / renderer / intro variants (--variant=NAME)
RUN_CMD_voodoo1=("nfs3.exe" "-voodoo")
RUN_CMD_nomovie=("nfs3.exe" "-voodoo2" "-nomovie")

RUN_CMD_d3d=("nfs3.exe" "-d3d")
RUN_WRAPPER_d3d="native"

RUN_CMD_soft=("nfs3.exe" "-softtri")
RUN_WRAPPER_soft="native"

_nfs3_install_official_car_pair() {
  local dest="$1" dir="$2" car_pat="$3" show_pat="$4"
  local car_exe="" show_exe="" f
  shopt -s nullglob
  for f in "${dir}"/${car_pat}; do car_exe="$f"; break; done
  for f in "${dir}"/${show_pat}; do show_exe="$f"; break; done
  shopt -u nullglob

  if [[ -f "$car_exe" ]]; then
    echo "[glide-wine] Installing official EA car: ${car_exe##*/}..." >&2
    env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
      "$RUNNER_WINE" "$car_exe" >/dev/null 2>&1 || true
    if [[ -f "$show_exe" ]]; then
      echo "[glide-wine] Installing official EA showcase: ${show_exe##*/}..." >&2
      env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
        "$RUNNER_WINE" "$show_exe" >/dev/null 2>&1 || true
    fi
  fi
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/NFS3HP.bin"
  mkdir -p "$dest"

  echo "[glide-wine] Extracting NFS III CD payload from ${img##*/}..." >&2
  extract_iso "$img" "$dest" \
    FEDATA GAMEDATA NFS3.EXE VOODOO2A.DLL VOODOOA.DLL D3DA.DLL SOFTTRIA.DLL EACSND.DLL NFS3.ICO

  chmod -R u+w -- "$dest"
  mkdir -p "${dest}/fedata/config" "${dest}/fedata/save" "${dest}/fedata/stats/prh" "${dest}/fedata/stats/carspecs"

  # 27-line install.win matching SETUP/ENGLISH/SETUP.INS (line 1 = language, line 2 = local|remote; audio/movies streamed from D:\)
  write_crlf_file "${dest}/install.win" <<'EOF'
english
local
.\GameData\
.\GameData\Tracks\
.\GameData\Tracks\Tutor\
.\GameData\CarModel\
.\GameData\Render\pc\
.\GameData\DashHud\
D:\GameData\Audio\pc\
.\GameData\Audio\SFX\
.\GameData\Audio\Speech\English\
.\GameData\Audio\Speech\German\
.\GameData\Audio\Speech\French\
.\GameData\Audio\Speech\Spanish\
.\GameData\Audio\Speech\Italian\
.\FeData\art\
.\FeData\text\
.\FeData\text\
.\FeData\save\
.\FeData\stats\
.\FeData\config\
D:\FeData\audio\
.\FeData\Art\Slides\
.\FeData\Art\Track\
.\FeData\Art\Showcase\
D:\FeData\movies\
.\FeData\stats\prh\
EOF

  strip_glide_dlls "$dest"
  setup_fake_cd "$WINE_PREFIX" "d" "$dest" "NFS3"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local stage="${WINE_PREFIX}/.nfs3_cars_stage"
  mkdir -p "$dest"

  # Keep CD volume label + App Paths current even if patch is run standalone.
  setup_fake_cd "$WINE_PREFIX" "d" "$dest" "NFS3"

  if (( INSTALL_BONUS_CARS )) && [[ -d "${PATCH_DIR}/cars from another editions" ]]; then
    shopt -s nullglob
    local car_rar
    for car_rar in "${PATCH_DIR}/cars from another editions"/*.rar; do
      echo "[glide-wine] Merging bonus car pack: ${car_rar##*/}..." >&2
      rm -rf -- "$stage"
      extract_patch "$car_rar" "$stage"
      merge_tree_ci "$stage" "$dest"
    done
    shopt -u nullglob
    rm -rf -- "$stage"
  fi

  if (( INSTALL_OFFICIAL_CARS )) && [[ -d "${PATCH_DIR}/official add-ons cars" ]]; then
    cmd_reg
    shopt -s nullglob
    local subdir
    for subdir in "${PATCH_DIR}/official add-ons cars"/*; do
      [[ -d "$subdir" ]] || continue
      case "${subdir##*/}" in
        Ferrari*) _nfs3_install_official_car_pair "$dest" "$subdir" "456g_*.exe" "sh456g_*.exe" ;;
        Jaguar*)  _nfs3_install_official_car_pair "$dest" "$subdir" "jxkr_*.exe" "shjxkr_*.exe" ;;
        Lister*)  _nfs3_install_official_car_pair "$dest" "$subdir" "lstm_*.exe" "shlstm_*.exe" ;;
        Spectre*) _nfs3_install_official_car_pair "$dest" "$subdir" "sr42_*.exe" "shSr42_*.exe" ;;
      esac
    done
    shopt -u nullglob
  fi

  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
  setup_fake_cd "$WINE_PREFIX" "d" "$dest" "NFS3"
}
