# Need for Speed: High Stakes / Road Challenge (1999, EA Canada) - glide-wine configuration
# Glide 3.x (nfshs.exe + voodoo2a.dll -> glide3x.dll, up to 1600x1200 on Voodoo3)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Need for Speed High Stakes"
WIN_GAME_DIR="Program Files (x86)/Need For Speed Road Challenge (High Stakes)"
RUN_CMD=("nfshs.exe")

# Leave CPU_AFFINITY unset by default so glide-ng's multi-threaded AVX2/AVX-512
# Software rasterizer can scale across cores (reaches 60 FPS at 1024x768).
# Uncomment only if you encounter legacy FMV / timer races on a specific host:
# CPU_AFFINITY="0"
DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/NFS_Road_Challenge.ccd"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock InstallShield 5 D:\SETUP.EXE fails under Wine with MoveData error -117.
# Use the modern Inno Setup replacement installer (NFS4RCHS.exe) from patches/.
INST_CMD=("C:\\.nfs4_inst\\NFS4RCHS.exe")
CONF_CMD=("cmd" "/c" "cd /d 3dSetup && 3dsetup.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
# Inno Setup 5.5 (NFS4RCHS.exe) requires winxp or newer.
# Keep Triple Buffer = 0 (enabling Triple Buffering triggers AMF=5 screen.c(563)).
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|3D Device Description|REG_SZ|3Dfx Voodoo 2'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|3D Card|REG_SZ|3Dfx Voodoo 2'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|Thrash Driver|REG_SZ|voodoo2'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|Group|REG_SZ|3Dfx'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|D3D Device|REG_DWORD|0'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|Triple Buffer|REG_DWORD|0'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|Hardware Acceleration|REG_DWORD|1'
  'HKLM\Software\Electronic Arts\Need For Speed High Stakes|Thrash Resolution|REG_SZ|1024x768'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_800=("nfshs.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_960=("nfshs.exe")
RUN_GAMESCOPE_960="960x720"

RUN_CMD_1024=("nfshs.exe")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_1600=("nfshs.exe")
RUN_GAMESCOPE_1600="1600x1200"

# Thrash renderer comparison variant (--variant=software;
# pre_run() switches EA's Thrash registry keys automatically before launch).
RUN_CMD_software=("nfshs.exe")
RUN_WRAPPER_software="native"
RUN_GAMESCOPE_software="1024x768"

# === Lifecycle Hooks ==========================================================
_nfs4_apply_thrash_reg() {
  local mode="$1"
  local key='HKLM\Software\Electronic Arts\Need For Speed High Stakes'
  case "$mode" in
    software)
      REG_KEYS=(
        "${key}|Group|REG_SZ|Software"
        "${key}|Thrash Driver|REG_SZ|softtri"
        "${key}|3D Card|REG_SZ|Software Renderer"
        "${key}|3D Device Description|REG_SZ|Software Renderer"
        "${key}|D3D Device|REG_DWORD|0"
        "${key}|Hardware Acceleration|REG_DWORD|0"
        "${key}|Triple Buffer|REG_DWORD|0"
      )
      ;;
    *)
      REG_KEYS=(
        "${key}|Group|REG_SZ|3Dfx"
        "${key}|Thrash Driver|REG_SZ|voodoo2"
        "${key}|3D Card|REG_SZ|3Dfx Voodoo 2"
        "${key}|3D Device Description|REG_SZ|3Dfx Voodoo 2"
        "${key}|D3D Device|REG_DWORD|0"
        "${key}|Hardware Acceleration|REG_DWORD|1"
        "${key}|Triple Buffer|REG_DWORD|0"
      )
      ;;
  esac
  cmd_reg
}

pre_install() {
  local stage="${WINE_PREFIX}/drive_c/.nfs4_inst"
  rm -rf -- "$stage"
  mkdir -p "$stage"
  extract_patch "${PATCH_DIR}/Need_for_Speed_High_Stakes_Installer.rar" "$stage"
}

post_install() {
  rm -rf -- "${WINE_PREFIX}/drive_c/.nfs4_inst"
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -d "$dest" ]]; then
    strip_glide_dlls "$dest"
  fi
  # Re-apply 3dfx Voodoo2 Thrash registry keys after NFS4RCHS.exe resets them to Software Renderer.
  cmd_reg
}

pre_run() {
  case "${ACTIVE_VARIANT:-}" in
    software) _nfs4_apply_thrash_reg "software" ;;
    *)        _nfs4_apply_thrash_reg "glide" ;;
  esac
}
