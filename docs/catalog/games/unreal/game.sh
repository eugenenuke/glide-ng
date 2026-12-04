# Unreal (1998, Epic MegaGames / Digital Extremes) - glide-wine configuration
# Retail CD (v200) + Official Unreal Patch v226f (GlideDrv.dll -> glide2x.dll)
# Optional: set APPLY_PATCH_227I=1 ./run.sh patch to overlay OldUnreal v227i.

GAME_MEDIA_DIR="${MEDIA_DIR}/Unreal"
WIN_GAME_DIR="Unreal/System"

# Disc-free once assets are extracted and CdPath=..\ is configured in Unreal.ini.
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

APPLY_PATCH_227I="${APPLY_PATCH_227I:-0}"

# Pin Unreal.exe to a single CPU core so v226's RDTSC/appSeconds() camera timer
# doesn't hitch on core migration during frame-cap sleeps.
CPU_AFFINITY="0"

# Do NOT enable DEFAULT_GAMESCOPE: Unreal v226's GetCursorPos/SetCursorPos
# mouse warping goes haywire inside Gamescope.
# Pass --gamescope=1024x768 explicitly if needed for --sw on bare XWayland.
DEFAULT_GAMESCOPE=""

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
)

INST_CMD=()
PATCH_CMD=()
RUN_CMD=("Unreal.exe")

# Resolution & renderer comparison baselines (--variant=NAME)
RUN_CMD_640=("Unreal.exe")
RUN_CMD_800=("Unreal.exe")
RUN_CMD_1024=("Unreal.exe")

RUN_CMD_1280=("Unreal.exe")
RUN_ENV_1280=("GLIDE_NG_CARD_MODEL=Voodoo3")

RUN_CMD_1600=("Unreal.exe")
RUN_ENV_1600=("GLIDE_NG_CARD_MODEL=Voodoo3")

RUN_CMD_soft=("Unreal.exe")
RUN_WRAPPER_soft="native"

RUN_CMD_d3d=("Unreal.exe")
RUN_WRAPPER_d3d="native"

_unreal_patch_ini() {
  local ini_path="$1" render_dev="$2" res_x="${3:-}" res_y="${4:-}" first_run="${5:-}"
  [[ -f "$ini_path" ]] || return 0
  python3 - "$ini_path" "$render_dev" "$res_x" "$res_y" "$first_run" <<'PY'
import sys

path, render_dev, res_x, res_y, first_run = sys.argv[1:6]
raw = open(path, "r", encoding="latin-1").read().splitlines()

updates = {
    "Engine.Engine": {
        "CdPath": "..\\",
        "GameRenderDevice": render_dev,
        "RenderDevice": render_dev,
    },
    "Core.System": {
        "CdPath": "..\\",
    },
    "Engine.GameEngine": {
        "CacheSizeMegs": "16",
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
if first_run:
    updates["FirstRun"] = {"FirstRun": first_run}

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
  local ini="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/Unreal.ini"
  [[ -f "$ini" ]] || return 0
  local dev="GlideDrv.GlideRenderDevice" rx="" ry=""
  case "${ACTIVE_VARIANT:-}" in
    soft) dev="SoftDrv.SoftwareRenderDevice" ;;
    d3d)  dev="D3DDrv.D3DRenderDevice" ;;
    640)  rx="640"; ry="480" ;;
    800)  rx="800"; ry="600" ;;
    1024) rx="1024"; ry="768" ;;
    1280) rx="1280"; ry="1024" ;;
    1600) rx="1600"; ry="1200" ;;
  esac
  _unreal_patch_ini "$ini" "$dev" "$rx" "$ry" ""
}

post_install() {
  local root="${WINE_PREFIX}/drive_c/Unreal"
  local img="${GAME_MEDIA_DIR}/Unreal (USA).bin"
  local stage="${WINE_PREFIX}/.unreal_cd_stage"

  rm -rf -- "$stage"
  mkdir -p "$root" "$stage"
  chmod -R u+w -- "$root" 2>/dev/null || true

  echo "[glide-wine] Extracting Unreal (USA) CD payload from ${img##*/}..." >&2
  extract_iso "$img" "$stage" Help Maps Music Sounds System Textures
  merge_tree_ci "$stage" "$root"

  if [[ -f "${root}/System/Default.ini" && ! -f "${root}/System/Unreal.ini" ]]; then
    cp -f -- "${root}/System/Default.ini" "${root}/System/Unreal.ini"
  fi
  _unreal_patch_ini "${root}/System/Unreal.ini" "GlideDrv.GlideRenderDevice" "800" "600" "False"

  rm -rf -- "$stage"
  chmod -R u+w -- "$root"
  strip_glide_dlls "${root}/System"
}

post_patch() {
  local root="${WINE_PREFIX}/drive_c/Unreal"
  local img="${GAME_MEDIA_DIR}/Unreal (USA).bin"
  local rar226="${PATCH_DIR}/Unreal_226_patch.rar"
  local rar227="${PATCH_DIR}/Unreal_277i_patch.rar"
  local stage="${WINE_PREFIX}/.unreal_patch_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$root"
  chmod -R u+w -- "$root" 2>/dev/null || true

  if [[ -f "$rar226" && ! -f "${root}/.patch_226f_applied" ]]; then
    extract_patch "$rar226" "${stage}/226"
    if [[ -f "${stage}/226/unrealpatch226final.exe" ]]; then
      # Stage an untouched read-only CD tree on D: separate from C:\Unreal so
      # delta-patching System\UnrealI.u never reads its own modified target file.
      echo "[glide-wine] Staging untouched CD System/ on D: for v226f delta patcher..." >&2
      extract_iso "$img" "${stage}/cd" System
      setup_fake_cd "$WINE_PREFIX" "d" "${stage}/cd" "UNREAL"
      echo "[glide-wine] Launching Unreal v226f patcher (confirm C:\\Unreal and D:\\)..." >&2
      (
        cd "$root"
        env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
          "$RUNNER_WINE" "${stage}/226/unrealpatch226final.exe"
      )
      rm -f -- "${WINE_PREFIX}/dosdevices/d:"
      touch "${root}/.patch_226f_applied"
    fi
  fi

  if (( APPLY_PATCH_227I )) && [[ -f "$rar227" ]]; then
    extract_patch "$rar227" "${stage}/227i"
    if [[ -f "${stage}/227i/UnrealClassicPatch227i.exe" ]]; then
      echo "[glide-wine] Launching OldUnreal v227i Classic patcher (confirm C:\\Unreal)..." >&2
      (
        cd "$root"
        env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
          "$RUNNER_WINE" "${stage}/227i/UnrealClassicPatch227i.exe"
      )
    fi
  fi

  _unreal_patch_ini "${root}/System/Unreal.ini" "GlideDrv.GlideRenderDevice" "800" "600" "226"

  rm -rf -- "$stage"
  chmod -R u+w -- "$root"
  strip_glide_dlls "${root}/System"
}
