# Configuration loading & layered path auto-discovery for glide-wine.

capture_cli_env_overrides() {
  CLI_DEFAULT_WRAPPER="${DEFAULT_WRAPPER-}"
  CLI_DEFAULT_DDRAW="${DEFAULT_DDRAW-}"
  CLI_DEFAULT_D3D="${DEFAULT_D3D-}"
  CLI_DEFAULT_RUNNER="${DEFAULT_RUNNER-}"
  CLI_DEFAULT_VARIANT="${DEFAULT_VARIANT-}"
  CLI_DEFAULT_PRESET="${DEFAULT_PRESET-}"
  CLI_DEFAULT_DESKTOP="${DEFAULT_DESKTOP-}"
  CLI_DEFAULT_GAMESCOPE="${DEFAULT_GAMESCOPE-}"
  CLI_GAMESCOPE_BIN="${GAMESCOPE_BIN-}"
  CLI_WINE_ARCH="${WINE_ARCH-}"
  CLI_WINE_PREFIX="${WINE_PREFIX-}"
  CLI_GNG_WIN32_DIR="${GNG_WIN32_DIR-}"
  CLI_GNG_VERSIONS_DIR="${GNG_VERSIONS_DIR-}"
  CLI_GNG_DEFAULT_VERSION="${GNG_DEFAULT_VERSION-}"
  CLI_NGLIDE_DIR="${NGLIDE_DIR-}"
  CLI_NGLIDE_VERSIONS_DIR="${NGLIDE_VERSIONS_DIR-}"
  CLI_NGLIDE_DEFAULT_VERSION="${NGLIDE_DEFAULT_VERSION-}"
  CLI_DGVOODOO_DIR="${DGVOODOO_DIR-}"
  CLI_DGVOODOO_NAPALM_DIR="${DGVOODOO_NAPALM_DIR-}"
  CLI_DGVOODOO_VERSIONS_DIR="${DGVOODOO_VERSIONS_DIR-}"
  CLI_DGVOODOO_DEFAULT_VERSION="${DGVOODOO_DEFAULT_VERSION-}"
  CLI_GXVK_DIR="${GXVK_DIR-}"
  CLI_GXVK_VERSIONS_DIR="${GXVK_VERSIONS_DIR-}"
  CLI_GXVK_DEFAULT_VERSION="${GXVK_DEFAULT_VERSION-}"
  CLI_DDRAW_DIR="${DDRAW_DIR-}"
  CLI_DDRAW_CNC_DIR="${DDRAW_CNC_DIR-}"
  CLI_DDRAW_DGVOODOO_DIR="${DDRAW_DGVOODOO_DIR-}"
  CLI_DDRAW_DXWRAPPER_DIR="${DDRAW_DXWRAPPER_DIR-}"
  CLI_DDRAW_COMPAT_DIR="${DDRAW_COMPAT_DIR-}"
  CLI_D3D_DIR="${D3D_DIR-}"
  CLI_D3D_DXVK_DIR="${D3D_DXVK_DIR-}"
  CLI_D3D_DXVK_VERSIONS_DIR="${D3D_DXVK_VERSIONS_DIR-}"
  CLI_D3D_DXVK_DEFAULT_VERSION="${D3D_DXVK_DEFAULT_VERSION-}"
  CLI_D3D_D7VK_DIR="${D3D_D7VK_DIR-}"
  CLI_D3D_D7VK_VERSIONS_DIR="${D3D_D7VK_VERSIONS_DIR-}"
  CLI_D3D_D7VK_DEFAULT_VERSION="${D3D_D7VK_DEFAULT_VERSION-}"
  CLI_WINE_RUNNERS_DIR="${WINE_RUNNERS_DIR-}"
  CLI_STEAM_COMMON_DIR="${STEAM_COMMON_DIR-}"
  CLI_MEDIA_DIR="${MEDIA_DIR-}"
  CLI_GLIDE_NG_REPO="${GLIDE_NG_REPO-}"
  CLI_WINE_BIN="${WINE_BIN-}"
  CLI_UMU_BIN="${UMU_BIN-}"
  CLI_WINETRICKS_BIN="${WINETRICKS_BIN-}"
  CLI_CDEMU_DEV="${CDEMU_DEV-}"
  CLI_CD_DRIVE_LETTER="${CD_DRIVE_LETTER-}"
  CLI_WINEDLLOVERRIDES="${WINEDLLOVERRIDES-}"
  CLI_WINEPATH="${WINEPATH-}"
  CLI_GLIDE_NG_VK_CACHE_PATH="${GLIDE_NG_VK_CACHE_PATH-}"
}

detect_repo_root() {
  local candidate
  for candidate in "${GLIDE_NG_REPO:-}" "${TOOL_DIR}/../.." "${TOOL_DIR}/.."; do
    if [[ -n "$candidate" && -d "${candidate}/include/glide_ng" ]]; then
      (cd -P "$candidate" && pwd)
      return 0
    fi
  done
  echo ""
}

discover_catalog_dir() {
  local slug="${1:-}"
  [[ -n "$slug" ]] || return 0
  local sys_prefix="${GLIDE_NG_SYS_PREFIX:-/usr}"
  local cand
  for cand in \
    "${REPO_ROOT:+${REPO_ROOT}/docs/catalog/games/${slug}}" \
    "${sys_prefix}/share/glide-ng/catalog/games/${slug}" \
    "${sys_prefix}/share/glide-ng/catalog/${slug}"; do
    if [[ -n "$cand" && -d "$cand" ]]; then
      echo "$cand"
      return 0
    fi
  done
  echo ""
}

discover_first_bin() {
  local name path
  for name in "$@"; do
    path="$(command -v "$name" 2>/dev/null || true)"
    if [[ -n "$path" ]]; then
      echo "$path"
      return 0
    fi
  done
  echo ""
}

discover_first_win32_glide_dir() {
  local dir
  for dir in "$@"; do
    [[ -n "$dir" && -d "$dir" ]] || continue
    if find "$dir" -maxdepth 1 \( -type f -o -type l \) \( -iname 'glide.dll' -o -iname 'glide2x.dll' -o -iname 'glide3x.dll' \) -print -quit 2>/dev/null | grep -q .; then
      echo "$dir"
      return 0
    fi
  done
  echo ""
}

load_global_config() {
  GLIDE_NG_REPO=""
  REPO_ROOT=""
  GNG_WIN32_DIR=""
  GNG_VERSIONS_DIR=""
  GNG_DEFAULT_VERSION=""
  NGLIDE_DIR=""
  NGLIDE_VERSIONS_DIR=""
  NGLIDE_DEFAULT_VERSION=""
  DGVOODOO_DIR=""
  DGVOODOO_NAPALM_DIR=""
  DGVOODOO_VERSIONS_DIR=""
  DGVOODOO_DEFAULT_VERSION=""
  GXVK_DIR=""
  GXVK_VERSIONS_DIR=""
  GXVK_DEFAULT_VERSION=""
  DDRAW_DIR=""
  DDRAW_CNC_DIR=""
  DDRAW_DGVOODOO_DIR=""
  DDRAW_DXWRAPPER_DIR=""
  DDRAW_COMPAT_DIR=""
  D3D_DIR=""
  D3D_DXVK_DIR=""
  D3D_DXVK_VERSIONS_DIR=""
  D3D_DXVK_DEFAULT_VERSION=""
  D3D_D7VK_DIR=""
  D3D_D7VK_VERSIONS_DIR=""
  D3D_D7VK_DEFAULT_VERSION=""
  WINE_RUNNERS_DIR=""
  STEAM_COMMON_DIR=""
  MEDIA_DIR=""
  WINE_BIN=""
  UMU_BIN=""
  WINETRICKS_BIN=""
  GAMESCOPE_BIN=""
  DEFAULT_WRAPPER="gng"
  DEFAULT_DDRAW="builtin"
  DEFAULT_D3D="builtin"
  DEFAULT_RUNNER="system"
  DEFAULT_GAMESCOPE=""
  GAMESCOPE_ARGS=()
  CDEMU_DEV="0"
  CD_DRIVE_LETTER="d"
  WINE_ARCH_DEFAULT="win64"
  LAUNCHER_CONF="${GLIDE_WINE_CONF:-${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/wine-launcher.conf}"
  LAUNCHER_CONF_LOADED=""

  if [[ -f "${TOOL_DIR}/common.sh" ]]; then
    # shellcheck disable=SC1091
    source "${TOOL_DIR}/common.sh"
  fi

  if [[ -f "$LAUNCHER_CONF" ]]; then
    # shellcheck disable=SC1090
    source "$LAUNCHER_CONF"
    LAUNCHER_CONF_LOADED="$LAUNCHER_CONF"
  fi

  [[ -n "$CLI_GLIDE_NG_REPO" ]] && GLIDE_NG_REPO="$CLI_GLIDE_NG_REPO"
  [[ -n "$CLI_GNG_WIN32_DIR" ]] && GNG_WIN32_DIR="$CLI_GNG_WIN32_DIR"
  [[ -n "$CLI_GNG_VERSIONS_DIR" ]] && GNG_VERSIONS_DIR="$CLI_GNG_VERSIONS_DIR"
  [[ -n "$CLI_GNG_DEFAULT_VERSION" ]] && GNG_DEFAULT_VERSION="$CLI_GNG_DEFAULT_VERSION"
  [[ -n "$CLI_NGLIDE_DIR" ]] && NGLIDE_DIR="$CLI_NGLIDE_DIR"
  [[ -n "$CLI_NGLIDE_VERSIONS_DIR" ]] && NGLIDE_VERSIONS_DIR="$CLI_NGLIDE_VERSIONS_DIR"
  [[ -n "$CLI_NGLIDE_DEFAULT_VERSION" ]] && NGLIDE_DEFAULT_VERSION="$CLI_NGLIDE_DEFAULT_VERSION"
  [[ -n "$CLI_DGVOODOO_DIR" ]] && DGVOODOO_DIR="$CLI_DGVOODOO_DIR"
  [[ -n "$CLI_DGVOODOO_NAPALM_DIR" ]] && DGVOODOO_NAPALM_DIR="$CLI_DGVOODOO_NAPALM_DIR"
  [[ -n "$CLI_DGVOODOO_VERSIONS_DIR" ]] && DGVOODOO_VERSIONS_DIR="$CLI_DGVOODOO_VERSIONS_DIR"
  [[ -n "$CLI_DGVOODOO_DEFAULT_VERSION" ]] && DGVOODOO_DEFAULT_VERSION="$CLI_DGVOODOO_DEFAULT_VERSION"
  [[ -n "$CLI_GXVK_DIR" ]] && GXVK_DIR="$CLI_GXVK_DIR"
  [[ -n "$CLI_GXVK_VERSIONS_DIR" ]] && GXVK_VERSIONS_DIR="$CLI_GXVK_VERSIONS_DIR"
  [[ -n "$CLI_GXVK_DEFAULT_VERSION" ]] && GXVK_DEFAULT_VERSION="$CLI_GXVK_DEFAULT_VERSION"
  [[ -n "$CLI_DDRAW_DIR" ]] && DDRAW_DIR="$CLI_DDRAW_DIR"
  [[ -n "$CLI_DDRAW_CNC_DIR" ]] && DDRAW_CNC_DIR="$CLI_DDRAW_CNC_DIR"
  [[ -n "$CLI_DDRAW_DGVOODOO_DIR" ]] && DDRAW_DGVOODOO_DIR="$CLI_DDRAW_DGVOODOO_DIR"
  [[ -n "$CLI_DDRAW_DXWRAPPER_DIR" ]] && DDRAW_DXWRAPPER_DIR="$CLI_DDRAW_DXWRAPPER_DIR"
  [[ -n "$CLI_DDRAW_COMPAT_DIR" ]] && DDRAW_COMPAT_DIR="$CLI_DDRAW_COMPAT_DIR"
  [[ -n "$CLI_D3D_DIR" ]] && D3D_DIR="$CLI_D3D_DIR"
  [[ -n "$CLI_D3D_DXVK_DIR" ]] && D3D_DXVK_DIR="$CLI_D3D_DXVK_DIR"
  [[ -n "$CLI_D3D_DXVK_VERSIONS_DIR" ]] && D3D_DXVK_VERSIONS_DIR="$CLI_D3D_DXVK_VERSIONS_DIR"
  [[ -n "$CLI_D3D_DXVK_DEFAULT_VERSION" ]] && D3D_DXVK_DEFAULT_VERSION="$CLI_D3D_DXVK_DEFAULT_VERSION"
  [[ -n "$CLI_D3D_D7VK_DIR" ]] && D3D_D7VK_DIR="$CLI_D3D_D7VK_DIR"
  [[ -n "$CLI_D3D_D7VK_VERSIONS_DIR" ]] && D3D_D7VK_VERSIONS_DIR="$CLI_D3D_D7VK_VERSIONS_DIR"
  [[ -n "$CLI_D3D_D7VK_DEFAULT_VERSION" ]] && D3D_D7VK_DEFAULT_VERSION="$CLI_D3D_D7VK_DEFAULT_VERSION"
  [[ -n "$CLI_WINE_RUNNERS_DIR" ]] && WINE_RUNNERS_DIR="$CLI_WINE_RUNNERS_DIR"
  [[ -n "$CLI_STEAM_COMMON_DIR" ]] && STEAM_COMMON_DIR="$CLI_STEAM_COMMON_DIR"
  [[ -n "$CLI_MEDIA_DIR" ]] && MEDIA_DIR="$CLI_MEDIA_DIR"
  [[ -n "$CLI_WINE_BIN" ]] && WINE_BIN="$CLI_WINE_BIN"
  [[ -n "$CLI_UMU_BIN" ]] && UMU_BIN="$CLI_UMU_BIN"
  [[ -n "$CLI_WINETRICKS_BIN" ]] && WINETRICKS_BIN="$CLI_WINETRICKS_BIN"
  [[ -n "$CLI_GAMESCOPE_BIN" ]] && GAMESCOPE_BIN="$CLI_GAMESCOPE_BIN"
  [[ -n "$CLI_DEFAULT_WRAPPER" ]] && DEFAULT_WRAPPER="$CLI_DEFAULT_WRAPPER"
  [[ -n "$CLI_DEFAULT_DDRAW" ]] && DEFAULT_DDRAW="$CLI_DEFAULT_DDRAW"
  [[ -n "$CLI_DEFAULT_D3D" ]] && DEFAULT_D3D="$CLI_DEFAULT_D3D"
  [[ -n "$CLI_DEFAULT_RUNNER" ]] && DEFAULT_RUNNER="$CLI_DEFAULT_RUNNER"
  [[ -n "$CLI_DEFAULT_GAMESCOPE" ]] && DEFAULT_GAMESCOPE="$CLI_DEFAULT_GAMESCOPE"
  [[ -n "$CLI_CDEMU_DEV" ]] && CDEMU_DEV="$CLI_CDEMU_DEV"
  [[ -n "$CLI_CD_DRIVE_LETTER" ]] && CD_DRIVE_LETTER="$CLI_CD_DRIVE_LETTER"

  REPO_ROOT="$(detect_repo_root)"
  [[ -z "$GLIDE_NG_REPO" && -n "$REPO_ROOT" ]] && GLIDE_NG_REPO="$REPO_ROOT"

  local sys_prefix="${GLIDE_NG_SYS_PREFIX:-/usr}"
  if [[ -z "$GNG_WIN32_DIR" ]]; then
    local win32_candidates=()
    if [[ -n "$REPO_ROOT" ]]; then
      win32_candidates+=("${REPO_ROOT}/build_release/win32/bin" "${REPO_ROOT}/build/win32/bin")
    fi
    win32_candidates+=("${sys_prefix}/share/glide-ng/win32")
    GNG_WIN32_DIR="$(discover_first_win32_glide_dir "${win32_candidates[@]}")"
  fi

  if [[ -z "$DGVOODOO_NAPALM_DIR" && -n "$DGVOODOO_DIR" && -d "${DGVOODOO_DIR}/Napalm" ]]; then
    DGVOODOO_NAPALM_DIR="${DGVOODOO_DIR}/Napalm"
  fi

  # Prefer user's configured DGVOODOO_DIR for versioned subdirs when it holds
  # versioned folders (instead of top-level DLLs) before falling back to Lutris.
  if [[ -z "$DGVOODOO_VERSIONS_DIR" && -n "$DGVOODOO_DIR" && -d "$DGVOODOO_DIR" ]]; then
    if [[ -z "$(discover_first_win32_glide_dir "$DGVOODOO_DIR")" ]]; then
      DGVOODOO_VERSIONS_DIR="$DGVOODOO_DIR"
      DGVOODOO_DIR=""
    fi
  fi

  if [[ -z "$DGVOODOO_VERSIONS_DIR" && -d "${HOME}/.local/share/lutris/runtime/dgvoodoo2" ]]; then
    DGVOODOO_VERSIONS_DIR="${HOME}/.local/share/lutris/runtime/dgvoodoo2"
  fi

  if [[ -z "$GXVK_VERSIONS_DIR" && -n "$GXVK_DIR" && -d "$GXVK_DIR" ]]; then
    if [[ -z "$(discover_first_win32_glide_dir "$GXVK_DIR")" ]]; then
      GXVK_VERSIONS_DIR="$GXVK_DIR"
      GXVK_DIR=""
    fi
  fi

  if [[ -n "$DDRAW_DIR" ]]; then
    [[ -z "$DDRAW_CNC_DIR" && -d "${DDRAW_DIR}/cnc-ddraw" ]] && DDRAW_CNC_DIR="${DDRAW_DIR}/cnc-ddraw"
    [[ -z "$DDRAW_DGVOODOO_DIR" && -d "${DDRAW_DIR}/dgvoodoo" ]] && DDRAW_DGVOODOO_DIR="${DDRAW_DIR}/dgvoodoo"
    [[ -z "$DDRAW_DXWRAPPER_DIR" && -d "${DDRAW_DIR}/dxwrapper" ]] && DDRAW_DXWRAPPER_DIR="${DDRAW_DIR}/dxwrapper"
    [[ -z "$DDRAW_COMPAT_DIR" && -d "${DDRAW_DIR}/ddrawcompat" ]] && DDRAW_COMPAT_DIR="${DDRAW_DIR}/ddrawcompat"
    if [[ -z "$D3D_DIR" && -d "${DDRAW_DIR%/ddraw}/d3d" ]]; then
      D3D_DIR="${DDRAW_DIR%/ddraw}/d3d"
    fi
  fi

  if [[ -n "$D3D_DIR" ]]; then
    [[ -z "$D3D_DXVK_VERSIONS_DIR" && -z "$D3D_DXVK_DIR" && -d "${D3D_DIR}/dxvk" ]] && D3D_DXVK_VERSIONS_DIR="${D3D_DIR}/dxvk"
    [[ -z "$D3D_D7VK_VERSIONS_DIR" && -z "$D3D_D7VK_DIR" && -d "${D3D_DIR}/d7vk" ]] && D3D_D7VK_VERSIONS_DIR="${D3D_DIR}/d7vk"
  fi
  if [[ -z "$D3D_DXVK_VERSIONS_DIR" && -n "$D3D_DXVK_DIR" && -d "$D3D_DXVK_DIR" ]]; then
    if ! find "$D3D_DXVK_DIR" -maxdepth 1 \( -type f -o -type l \) -iname '*.dll' -print -quit 2>/dev/null | grep -q . \
       && ! find "${D3D_DXVK_DIR}/x32" -maxdepth 1 \( -type f -o -type l \) -iname '*.dll' -print -quit 2>/dev/null | grep -q .; then
      D3D_DXVK_VERSIONS_DIR="$D3D_DXVK_DIR"
      D3D_DXVK_DIR=""
    fi
  fi
  if [[ -z "$D3D_D7VK_VERSIONS_DIR" && -n "$D3D_D7VK_DIR" && -d "$D3D_D7VK_DIR" ]]; then
    if ! find "$D3D_D7VK_DIR" -maxdepth 1 \( -type f -o -type l \) -iname '*.dll' -print -quit 2>/dev/null | grep -q . \
       && ! find "${D3D_D7VK_DIR}/x32" -maxdepth 1 \( -type f -o -type l \) -iname '*.dll' -print -quit 2>/dev/null | grep -q .; then
      D3D_D7VK_VERSIONS_DIR="$D3D_D7VK_DIR"
      D3D_D7VK_DIR=""
    fi
  fi

  if [[ -z "$STEAM_COMMON_DIR" && -d "${HOME}/.local/share/Steam/steamapps/common" ]]; then
    STEAM_COMMON_DIR="${HOME}/.local/share/Steam/steamapps/common"
  fi

  [[ -z "$WINE_BIN" ]] && WINE_BIN="$(discover_first_bin wine)"
  [[ -z "$UMU_BIN" ]] && UMU_BIN="$(discover_first_bin umu-run)"
  [[ -z "$WINETRICKS_BIN" ]] && WINETRICKS_BIN="$(discover_first_bin winetricks)"
  [[ -z "$GAMESCOPE_BIN" ]] && GAMESCOPE_BIN="$(discover_first_bin gamescope)"

  GLOBAL_DEFAULT_WRAPPER="$DEFAULT_WRAPPER"
  GLOBAL_DEFAULT_DDRAW="$DEFAULT_DDRAW"
  GLOBAL_DEFAULT_D3D="$DEFAULT_D3D"
  GLOBAL_DEFAULT_RUNNER="$DEFAULT_RUNNER"
  GLOBAL_DEFAULT_GAMESCOPE="$DEFAULT_GAMESCOPE"
  GLOBAL_GAMESCOPE_ARGS=(${GAMESCOPE_ARGS[@]+"${GAMESCOPE_ARGS[@]}"})
}

reset_game_vars() {
  DEFAULT_WRAPPER="${GLOBAL_DEFAULT_WRAPPER:-gng}"
  DEFAULT_DDRAW="${GLOBAL_DEFAULT_DDRAW:-builtin}"
  DEFAULT_D3D="${GLOBAL_DEFAULT_D3D:-builtin}"
  DEFAULT_RUNNER="${GLOBAL_DEFAULT_RUNNER:-system}"
  DEFAULT_VARIANT=""
  DEFAULT_PRESET=""
  DEFAULT_DESKTOP=""
  DEFAULT_GAMESCOPE="${GLOBAL_DEFAULT_GAMESCOPE:-}"
  GAMESCOPE_ARGS=(${GLOBAL_GAMESCOPE_ARGS[@]+"${GLOBAL_GAMESCOPE_ARGS[@]}"})
  CPU_AFFINITY=""
  GAME_MEDIA_DIR="${MEDIA_DIR:-}"
  WINE_PREFIX="$GAME_DIR"
  WINE_ARCH=""
  WIN_GAME_DIR=""
  CDIMG=""
  INSTALL_CDIMG=""
  CDIMG_INSTALL=""
  CD_METHOD="auto"
  PATCH_DIR=""
  PATCH_ARCHIVE=""
  PATCH_ARCHIVES=()
  PATCH_DEST=""
  BINARY_PATCHES=()
  WINETRICKS_VERBS=()
  DLL_OVERRIDES=()
  REG_FILES=()
  REG_KEYS=()
  UMU_GAMEID="0"
  INST_CMD=()
  CONF_CMD=()
  PATCH_CMD=()
  SHELL_CMD=()
  RUN_CMD=()
  GAME_ENV=()

  local pfx v
  for pfx in RUN_CMD_ RUN_ENV_ RUN_WRAPPER_ RUN_DDRAW_ RUN_D3D_ RUN_RUNNER_ RUN_DESKTOP_ RUN_GAMESCOPE_ RUN_AFFINITY_ RUN_DLL_; do
    while IFS= read -r v; do
      [[ -n "$v" ]] && unset "$v"
    done < <(compgen -A variable "$pfx" || true)
  done

  local fn
  for fn in pre_install post_install pre_patch post_patch pre_run post_run; do
    unset -f "$fn" 2>/dev/null || true
  done
}

load_game_config() {
  reset_game_vars
  local game_sh="${GAME_DIR}/game.sh"
  if [[ ! -f "$game_sh" ]]; then
    echo "Error: ${game_sh} not found." >&2
    echo "Run 'glide-wine init' or copy ${TOOL_DIR}/templates/game.sh.template to ./game.sh." >&2
    exit 1
  fi
  # shellcheck disable=SC1090
  source "$game_sh"

  [[ -n "$CLI_DEFAULT_WRAPPER" ]] && DEFAULT_WRAPPER="$CLI_DEFAULT_WRAPPER"
  [[ -n "$CLI_DEFAULT_DDRAW" ]] && DEFAULT_DDRAW="$CLI_DEFAULT_DDRAW"
  [[ -n "$CLI_DEFAULT_D3D" ]] && DEFAULT_D3D="$CLI_DEFAULT_D3D"
  [[ -n "$CLI_DEFAULT_RUNNER" ]] && DEFAULT_RUNNER="$CLI_DEFAULT_RUNNER"
  [[ -n "$CLI_DEFAULT_VARIANT" ]] && DEFAULT_VARIANT="$CLI_DEFAULT_VARIANT"
  [[ -n "$CLI_DEFAULT_PRESET" ]] && DEFAULT_PRESET="$CLI_DEFAULT_PRESET"
  [[ -n "$CLI_DEFAULT_DESKTOP" ]] && DEFAULT_DESKTOP="$CLI_DEFAULT_DESKTOP"
  [[ -n "$CLI_DEFAULT_GAMESCOPE" ]] && DEFAULT_GAMESCOPE="$CLI_DEFAULT_GAMESCOPE"
  [[ -n "$CLI_WINE_ARCH" ]] && WINE_ARCH="$CLI_WINE_ARCH"
  [[ -n "$CLI_WINE_PREFIX" ]] && WINE_PREFIX="$CLI_WINE_PREFIX" || true
}
