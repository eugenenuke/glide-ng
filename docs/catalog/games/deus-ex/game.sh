# Deus Ex (2000, Ion Storm / Unreal Engine 1) — glide-wine configuration
# Glide 2.x (System/DeusEx.exe + System/GlideDrv.dll -> glide2x.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Deus Ex"
WIN_GAME_DIR="DeusEx/System"
RUN_CMD=("DeusEx.exe")

# Modern CPUs have invariant TSC; avoid pinning CPU_AFFINITY="0" so glide-ng's
# multi-threaded Software rasterizer ThreadPool can use all cores.
DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
# Alternative image in distro folder: "${GAME_MEDIA_DIR}/Deus Ex.iso"
CDIMG="${GAME_MEDIA_DIR}/DeusEx.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Unreal Engine 1 Setup.exe resolves ..\Maps\DX.dx relative to CWD, so it must
# be launched with D:\System as the working directory.
INST_CMD=("cmd" "/c" "cd /d D:\\System && if exist Setup.exe (Setup.exe) else (D:\\Setup.exe)")
CONF_CMD=("DeusEx.exe" "-firstrun")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("DeusEx.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("DeusEx.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("DeusEx.exe")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_1280=("DeusEx.exe")
RUN_GAMESCOPE_1280="1280x1024"

RUN_CMD_1600=("DeusEx.exe")
RUN_GAMESCOPE_1600="1600x1200"

RUN_CMD_d3d=("DeusEx.exe")
RUN_GAMESCOPE_d3d="1024x768"

RUN_CMD_sw=("DeusEx.exe")
RUN_GAMESCOPE_sw="1024x768"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local ini="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/DeusEx.ini"
  [[ -f "$ini" ]] || return 0

  local variant="${OPT_VARIANT:-}"
  local dev="GlideDrv.GlideRenderDevice"
  local w=1024 h=768
  case "$variant" in
    640)     w=640;  h=480 ;;
    800)     w=800;  h=600 ;;
    1024|"") w=1024; h=768 ;;
    1280)    w=1280; h=1024 ;;
    1600)    w=1600; h=1200 ;;
    d3d)     dev="D3DDrv.D3DRenderDevice"; w=1024; h=768 ;;
    sw)      dev="SoftDrv.SoftwareRenderDevice"; w=1024; h=768 ;;
  esac

  python3 - "$ini" "$dev" "$w" "$h" <<'PY'
import re, sys
path, dev, w, h = sys.argv[1:]
raw = open(path, "rb").read().decode("latin-1")
raw = re.sub(r"(?m)^(GameRenderDevice)=.*$", rf"\1={dev}\r", raw)
raw = re.sub(r"(?m)^(RenderDevice)=.*$", rf"\1={dev}\r", raw)
raw = re.sub(r"(?m)^(FullscreenViewportX)=.*$", rf"\1={w}\r", raw)
raw = re.sub(r"(?m)^(FullscreenViewportY)=.*$", rf"\1={h}\r", raw)
raw = raw.replace("\r\r", "\r")
open(path, "wb").write(raw.encode("latin-1"))
PY
}
