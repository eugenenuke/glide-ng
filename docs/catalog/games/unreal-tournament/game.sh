# Unreal Tournament (1999, Epic Games / Digital Extremes) - glide-wine configuration
# GOTY Edition (CD1) + Official Patch v436 (GlideDrv.dll -> glide2x.dll)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Unreal Tournament"
WIN_GAME_DIR="UnrealTournament/System"

CDIMG="${GAME_MEDIA_DIR}/UT_GOTY_CD1.iso"
CD_METHOD="cdemu"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Pin UnrealTournament.exe to a single CPU core so UE1 v436's RDTSC/appSeconds()
# timer never stutters on core migration (for --sw, use --variant=640 or 800).
CPU_AFFINITY="0"

# Do NOT enable DEFAULT_GAMESCOPE: UE1's GetCursorPos/SetCursorPos mouse
# warping misbehaves inside Gamescope.
DEFAULT_GAMESCOPE=""

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
)

INST_CMD=("D:\\Setup.exe")
PATCH_CMD=()
RUN_CMD=("UnrealTournament.exe")

# Resolution & renderer comparison baselines (--variant=NAME)
RUN_CMD_640=("UnrealTournament.exe")
RUN_CMD_800=("UnrealTournament.exe")
RUN_CMD_1024=("UnrealTournament.exe")

RUN_CMD_1280=("UnrealTournament.exe")
RUN_ENV_1280=("GLIDE_NG_CARD_MODEL=Voodoo3")

RUN_CMD_1600=("UnrealTournament.exe")
RUN_ENV_1600=("GLIDE_NG_CARD_MODEL=Voodoo3")

RUN_CMD_soft=("UnrealTournament.exe")
RUN_WRAPPER_soft="native"

RUN_CMD_d3d=("UnrealTournament.exe")
RUN_WRAPPER_d3d="native"

_ut_patch_ini() {
  local ini_path="$1" render_dev="$2" res_x="${3:-}" res_y="${4:-}"
  [[ -f "$ini_path" ]] || return 0
  python3 - "$ini_path" "$render_dev" "$res_x" "$res_y" <<'PY'
import sys

path, render_dev, res_x, res_y = sys.argv[1:5]
raw = open(path, "r", encoding="latin-1").read().splitlines()

updates = {
    "FirstRun": {
        "FirstRun": "436",
    },
    "Engine.Engine": {
        "GameRenderDevice": render_dev,
        "RenderDevice": render_dev,
    },
    "WinDrv.WindowsClient": {
        "StartupFullscreen": "True",
    },
    "GlideDrv.GlideRenderDevice": {
        "Resolution": "Default",
        "DetailTextures": "True",
        "ShinySurfaces": "True",
        "VolumetricLighting": "True",
        "Coronas": "True",
        "Translucency": "True",
    },
}
if res_x and res_y:
    updates["WinDrv.WindowsClient"]["FullscreenViewportX"] = res_x
    updates["WinDrv.WindowsClient"]["FullscreenViewportY"] = res_y

out = []
section = None
seen = {s: set() for s in updates}

def flush_missing(sec):
    if sec in updates:
        for k, v in updates[sec].items():
            if k.lower() not in seen[sec]:
                out.append(f"{k}={v}")

for line in raw:
    s = line.strip()
    if s.startswith("[") and s.endswith("]"):
        flush_missing(section)
        section = s[1:-1]
        out.append(line)
        continue
    if section in updates and "=" in line and not s.startswith(";"):
        k = line.split("=", 1)[0].strip()
        matched = None
        for uk in updates[section]:
            if uk.lower() == k.lower():
                matched = uk
                break
        if matched is not None:
            out.append(f"{matched}={updates[section][matched]}")
            seen[section].add(matched.lower())
            continue
    out.append(line)

flush_missing(section)
for sec, kv in updates.items():
    if not any(l.strip().lower() == f"[{sec.lower()}]" for l in out):
        out.append("")
        out.append(f"[{sec}]")
        for k, v in kv.items():
            out.append(f"{k}={v}")

with open(path, "w", encoding="latin-1", newline="\r\n") as fw:
    fw.write("\n".join(out) + "\n")
PY
}

pre_run() {
  local ini="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/UnrealTournament.ini"
  [[ -f "$ini" ]] || return 0
  local dev="GlideDrv.GlideRenderDevice" rx="1280" ry="1024"
  case "${ACTIVE_VARIANT:-}" in
    soft) dev="SoftDrv.SoftwareRenderDevice" ;;
    d3d)  dev="D3DDrv.D3DRenderDevice" ;;
    640)  rx="640"; ry="480" ;;
    800)  rx="800"; ry="600" ;;
    1024) rx="1024"; ry="768" ;;
    1280) rx="1280"; ry="1024" ;;
    1600) rx="1600"; ry="1200" ;;
  esac
  _ut_patch_ini "$ini" "$dev" "$rx" "$ry"
}

post_install() {
  local sysdir="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  strip_glide_dlls "$sysdir"
  if [[ -f "${sysdir}/Default.ini" && ! -f "${sysdir}/UnrealTournament.ini" ]]; then
    cp -f -- "${sysdir}/Default.ini" "${sysdir}/UnrealTournament.ini"
  fi
  _ut_patch_ini "${sysdir}/UnrealTournament.ini" "GlideDrv.GlideRenderDevice" "1024" "768"
}

post_patch() {
  local root="${WINE_PREFIX}/drive_c/UnrealTournament"
  local rar436="${PATCH_DIR}/Unreal_Tournament_436_Patch.rar"
  local stage="${WINE_PREFIX}/.ut_patch_stage"

  if [[ -f "$rar436" && ! -f "${root}/.patch_436_applied" ]]; then
    rm -rf -- "$stage"
    mkdir -p "$stage"
    extract_patch "$rar436" "$stage"
    if [[ -f "${stage}/utpatch436.exe" ]]; then
      echo "[glide-wine] Launching Unreal Tournament v436 patcher (confirm C:\\UnrealTournament)..." >&2
      (
        cd "$root"
        env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
          "$RUNNER_WINE" "${stage}/utpatch436.exe"
      )
      touch "${root}/.patch_436_applied"
    fi
    rm -rf -- "$stage"
  fi

  strip_glide_dlls "${root}/System"
  _ut_patch_ini "${root}/System/UnrealTournament.ini" "GlideDrv.GlideRenderDevice" "1024" "768"
}
