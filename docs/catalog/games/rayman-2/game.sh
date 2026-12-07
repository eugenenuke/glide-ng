# Rayman 2: The Great Escape (1999, Ubisoft) - glide-wine configuration
# Glide 2.x (Rayman2.exe + Dll/GliVd1vf.dll -> glide2x.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Rayman 2"
WIN_GAME_DIR="UbiSoft/Rayman2"
RUN_CMD=("Rayman2.exe")

DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear")
# Pin to 1 core to avoid loading-bar thread deadlock under multi-core ntsync.
CPU_AFFINITY="0"

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Rayman_2.iso"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock SetupUbi.exe fails under WoW64 Wine; copy uncompressed payload from CD
# (skipping 6.9 GB of anti-piracy decoy *.DAT files) and write Ubi.ini directly.
INST_CMD=()
CONF_CMD=("GXSetup.exe")
PATCH_CMD=()
SHELL_CMD=()

# Declarative SHA-256 patch replacing FindKernel32Base's broken SEH scan with
# GetModuleHandleA("KERNEL32.dll") so Rayman2.exe runs cleanly on win64 WoW64.
BINARY_PATCHES=(
  "rayman-2/kernel32-scan-fix"
)

# === Registry & Winetricks ====================================================
# winxp avoids 16-bit krnl386.exe16 thunks under win64 WoW64 Wine.
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("Rayman2.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("Rayman2.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("Rayman2.exe")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_1280=("Rayman2.exe")
RUN_GAMESCOPE_1280="1280x1024"

RUN_CMD_1600=("Rayman2.exe")
RUN_GAMESCOPE_1600="1600x1200"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local ubi_ini="${WINE_PREFIX}/drive_c/windows/UbiSoft/Ubi.ini"
  [[ -f "$ubi_ini" ]] || return 0

  local res="${ACTIVE_GAMESCOPE:-${DEFAULT_GAMESCOPE:-800x600}}"
  if [[ "$res" =~ ^([0-9]+)x([0-9]+)$ ]]; then
    local w="${BASH_REMATCH[1]}" h="${BASH_REMATCH[2]}"
    sed -i "s/^GLI_Mode=.*/GLI_Mode=1 - ${w} x ${h} x 16/" "$ubi_ini"
  fi
}
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local ubi_dir="${WINE_PREFIX}/drive_c/windows/UbiSoft"
  mkdir -p "$ubi_dir"

  if [[ -z "${CD_MOUNT_POINT:-}" || ! -f "${CD_MOUNT_POINT}/Rayman2.exe" ]]; then
    echo "Error: Rayman 2 CD not mounted at ${CD_MOUNT_POINT:-<none>}" >&2
    return 1
  fi

  echo "[glide-wine] Copying Rayman 2 files from CD (skipping 6.9 GB anti-piracy decoy *.DAT files)..." >&2
  [[ -e "$dest" ]] && chmod -R u+w -- "$dest"
  rm -rf -- "$dest"
  mkdir -p "$dest"

  local item
  for item in Rayman2.exe RAYMAN2.ICD GXSetup.exe clcd32.dll clokspl.exe \
              dplayerx.dll drvmgt.dll secdrv.sys loader.ini Rayman2.ico Dll; do
    if [[ -e "${CD_MOUNT_POINT}/${item}" ]]; then
      cp -r "${CD_MOUNT_POINT}/${item}" "$dest/"
    fi
  done
  (cd "${CD_MOUNT_POINT}" && tar cf - --exclude='Data/World/Levels/*.DAT' Data) | tar xf - -C "$dest"
  chmod -R u+w -- "$dest"
  [[ -f "$dest/Dll/SND_CPA_MMX.ini" && ! -f "$dest/Dll/SND_CPA.ini" ]] && \
    cp -f "$dest/Dll/SND_CPA_MMX.ini" "$dest/Dll/SND_CPA.ini"
  strip_glide_dlls "$dest"
  strip_glide_dlls "$dest/Dll"

  cat > "${ubi_dir}/Ubi.ini" <<'EOF'
[OSD]
Valid=TRUE

[INSTALLED PRODUCTS]
RAYMAN2

[RAYMAN2]
Directory=C:\UbiSoft\Rayman2\
CDDrive=D:\
Language=English
GLI_DllFile=GliVd1
GLI_Dll=Glide2
GLI_Driver=
GLI_Device=
GLI_Mode=1 - 800 x 600 x 16
PartMemory=8
Snow=0
EOF
}

post_patch() {
  local cd_fix="${PATCH_DIR}/Rayman_2_the_Great_Escape_Level_10_CD_fix.rar"
  if [[ -f "$cd_fix" ]]; then
    local stage="${WINE_PREFIX}/drive_c/.r2_patch"
    rm -rf -- "$stage"
    mkdir -p "$stage"
    echo "[glide-wine] Running official Level 10 CD fix (Ray2Patcher.exe)..." >&2
    extract_patch "$cd_fix" "$stage"
    if [[ -f "$stage/Ray2Patcher.exe" ]]; then
      WINEPREFIX="$WINE_PREFIX" "${RUNNER_WINE:-wine}" "C:\\.r2_patch\\Ray2Patcher.exe" || true
    fi
    rm -rf -- "$stage"
  fi
}
