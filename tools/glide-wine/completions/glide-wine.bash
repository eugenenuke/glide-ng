# Bash completion for glide-wine (invoked directly or via run-sh-dispatcher.bash)

_glide_wine_resolve_game_dir() {
  local cmd="${1:-}"
  local target_dir=""
  local j
  for (( j = 1; j < ${#COMP_WORDS[@]}; ++j )); do
    case "${COMP_WORDS[j]}" in
      -C|--game-dir)
        (( j + 1 < ${#COMP_WORDS[@]} )) && target_dir="${COMP_WORDS[j+1]}"
        ;;
      --game-dir=*)
        target_dir="${COMP_WORDS[j]#*=}"
        ;;
    esac
  done
  if [[ -z "$target_dir" ]]; then
    if [[ "$(basename -- "$cmd")" != "glide-wine" && "$cmd" == */* ]]; then
      target_dir="$(cd "$(dirname -- "$cmd")" 2>/dev/null && pwd || echo "$PWD")"
    else
      target_dir="$PWD"
    fi
  fi
  printf '%s\n' "$target_dir"
}

_glide_wine_extract_game_variants() {
  local target_dir
  target_dir="$(_glide_wine_resolve_game_dir "${1:-}")"
  local game_sh="${target_dir}/game.sh"
  [[ -f "$game_sh" ]] || return 0
  {
    grep -oE '^[[:space:]]*RUN_CMD_[A-Za-z0-9_]+=' "$game_sh" 2>/dev/null \
      | sed -E 's/^[[:space:]]*RUN_CMD_//; s/=$//'
    if grep -qE '^[[:space:]]*RUN_CMD=\(' "$game_sh" 2>/dev/null; then
      echo "default"
    fi
  } | LC_ALL=C sort -u
}

_glide_wine_extract_ini_presets() {
  local target_dir
  target_dir="$(_glide_wine_resolve_game_dir "${1:-}")"
  [[ -d "$target_dir" ]] || return 0
  [[ -f "${target_dir}/glide-ng.ini" ]] && echo "default"
  local f base name
  for f in "${target_dir}"/glide-ng.*.ini; do
    [[ -f "$f" ]] || continue
    base="$(basename -- "$f")"
    name="${base#glide-ng.}"
    name="${name%.ini}"
    if [[ -n "$name" && "$name" != "default" ]]; then
      echo "$name"
    fi
  done | LC_ALL=C sort -u
}

_glide_wine_list_wrappers() {
  local conf="${GLIDE_WINE_CONF:-${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/wine-launcher.conf}"
  (
    GNG_VERSIONS_DIR=""
    NGLIDE_VERSIONS_DIR=""
    DGVOODOO_VERSIONS_DIR=""
    GXVK_VERSIONS_DIR=""
    if [[ -f "$conf" ]]; then
      # shellcheck disable=SC1090
      source "$conf" >/dev/null 2>&1 || true
    fi
    [[ -z "$DGVOODOO_VERSIONS_DIR" && -n "${DGVOODOO_DIR:-}" && -d "${DGVOODOO_DIR:-}" ]] && DGVOODOO_VERSIONS_DIR="$DGVOODOO_DIR"
    [[ -z "$DGVOODOO_VERSIONS_DIR" && -d "${HOME}/.local/share/lutris/runtime/dgvoodoo2" ]] && DGVOODOO_VERSIONS_DIR="${HOME}/.local/share/lutris/runtime/dgvoodoo2"
    [[ -z "$GXVK_VERSIONS_DIR" && -n "${GXVK_DIR:-}" && -d "${GXVK_DIR:-}" ]] && GXVK_VERSIONS_DIR="$GXVK_DIR"
    printf '%s\n' gng nglide dgvoodoo dgvoodoo-napalm gxvk native
    local vdir d base
    shopt -s nullglob
    for pair in "gng:${GNG_VERSIONS_DIR}" "nglide:${NGLIDE_VERSIONS_DIR}" "dgvoodoo:${DGVOODOO_VERSIONS_DIR}" "dgvoodoo-napalm:${DGVOODOO_VERSIONS_DIR}" "gxvk:${GXVK_VERSIONS_DIR}"; do
      local wname="${pair%%:*}"
      vdir="${pair#*:}"
      [[ -n "$vdir" && -d "$vdir" ]] || continue
      for d in "${vdir}"/*; do
        [[ -d "$d" ]] || continue
        base="$(basename -- "$d")"
        printf '%s@%s\n' "$wname" "$base"
      done
    done
  ) | LC_ALL=C sort -u
}

_glide_wine_list_d3d() {
  local conf="${GLIDE_WINE_CONF:-${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/wine-launcher.conf}"
  (
    DDRAW_DIR=""
    D3D_DIR=""
    D3D_DXVK_VERSIONS_DIR=""
    D3D_D7VK_VERSIONS_DIR=""
    if [[ -f "$conf" ]]; then
      # shellcheck disable=SC1090
      source "$conf" >/dev/null 2>&1 || true
    fi
    if [[ -z "$D3D_DIR" && -n "$DDRAW_DIR" && -d "${DDRAW_DIR%/ddraw}/d3d" ]]; then
      D3D_DIR="${DDRAW_DIR%/ddraw}/d3d"
    fi
    [[ -z "$D3D_DXVK_VERSIONS_DIR" && -n "$D3D_DIR" && -d "${D3D_DIR}/dxvk" ]] && D3D_DXVK_VERSIONS_DIR="${D3D_DIR}/dxvk"
    [[ -z "$D3D_D7VK_VERSIONS_DIR" && -n "$D3D_DIR" && -d "${D3D_DIR}/d7vk" ]] && D3D_D7VK_VERSIONS_DIR="${D3D_DIR}/d7vk"
    printf '%s\n' builtin dxvk d7vk
    local pair wname vdir d base
    shopt -s nullglob
    for pair in "dxvk:${D3D_DXVK_VERSIONS_DIR}" "d7vk:${D3D_D7VK_VERSIONS_DIR}"; do
      wname="${pair%%:*}"
      vdir="${pair#*:}"
      [[ -n "$vdir" && -d "$vdir" ]] || continue
      for d in "${vdir}"/*; do
        [[ -d "$d" ]] || continue
        base="$(basename -- "$d")"
        printf '%s@%s\n' "$wname" "$base"
      done
    done
  ) | LC_ALL=C sort -u
}

_glide_wine_list_runners() {
  local conf="${GLIDE_WINE_CONF:-${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/wine-launcher.conf}"
  (
    WINE_RUNNERS_DIR=""
    STEAM_COMMON_DIR="${HOME}/.local/share/Steam/steamapps/common"
    if [[ -f "$conf" ]]; then
      # shellcheck disable=SC1090
      source "$conf" >/dev/null 2>&1 || true
    fi
    command -v wine >/dev/null 2>&1 && echo "system"
    local d
    shopt -s nullglob
    if [[ -n "$WINE_RUNNERS_DIR" && -d "$WINE_RUNNERS_DIR" ]]; then
      for d in "${WINE_RUNNERS_DIR}"/*; do
        [[ -d "$d" ]] || continue
        if [[ -x "${d}/proton" && -x "${d}/files/bin/wine" ]] || [[ -x "${d}/bin/wine" ]]; then
          basename -- "$d"
        fi
      done
    fi
    if [[ -n "$STEAM_COMMON_DIR" && -d "$STEAM_COMMON_DIR" ]]; then
      for d in "${STEAM_COMMON_DIR}"/Proton*; do
        [[ -d "$d" && -x "${d}/proton" ]] && basename -- "$d"
      done
    fi
  ) | LC_ALL=C sort -u
}

_glide_wine_detect_repo_root() {
  local resolved="${1:-}"
  local conf="${GLIDE_WINE_CONF:-${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/wine-launcher.conf}"
  (
    GLIDE_NG_REPO=""
    if [[ -f "$conf" ]]; then
      # shellcheck disable=SC1090
      source "$conf" >/dev/null 2>&1 || true
    fi
    local cand
    for cand in "$GLIDE_NG_REPO" "$(cd "$(dirname "$resolved")/../.." 2>/dev/null && pwd || true)"; do
      if [[ -n "$cand" && -d "${cand}/docs/catalog/games" ]]; then
        printf '%s\n' "$cand"
        exit 0
      fi
    done
  )
}

_glide_wine_complete() {
  local cmd="${COMP_WORDS[0]}"
  local cur="${COMP_WORDS[COMP_CWORD]}"
  local prev=""
  (( COMP_CWORD >= 1 )) && prev="${COMP_WORDS[COMP_CWORD-1]}"
  local resolved=""

  if [[ "$cmd" == */* ]]; then
    resolved="$(readlink -f -- "$cmd" 2>/dev/null || true)"
  else
    local path_cmd
    path_cmd="$(type -P -- "$cmd" 2>/dev/null || true)"
    [[ -n "$path_cmd" ]] && resolved="$(readlink -f -- "$path_cmd" 2>/dev/null || true)"
  fi
  [[ "$resolved" == */glide-wine/glide-wine || "$resolved" == */glide-wine ]] || return 0

  local eq_flag="" eq_val=""
  if (( COMP_CWORD >= 2 )) && [[ "$prev" == "=" ]]; then
    eq_flag="${COMP_WORDS[COMP_CWORD-2]}"
    eq_val="$cur"
  elif (( COMP_CWORD >= 3 )) && [[ "${COMP_WORDS[COMP_CWORD-2]}" == "=" ]]; then
    eq_flag="${COMP_WORDS[COMP_CWORD-3]}"
    eq_val="$cur"
  elif [[ "$cur" == --*=* ]]; then
    eq_flag="${cur%%=*}"
    eq_val="${cur#*=}"
  fi

  local repo_root
  repo_root="$(_glide_wine_detect_repo_root "$resolved")"

  if [[ -n "$eq_flag" ]]; then
    local vals=""
    case "$eq_flag" in
      --wrapper)
        vals="$(_glide_wine_list_wrappers | tr '\n' ' ')"
        ;;
      --ddraw)
        vals="builtin cnc-ddraw dgvoodoo dxwrapper ddrawcompat"
        ;;
      --d3d)
        vals="$(_glide_wine_list_d3d | tr '\n' ' ')"
        ;;
      --runner)
        vals="$(_glide_wine_list_runners | tr '\n' ' ')"
        ;;
      --arch)
        vals="win32 win64"
        ;;
      --desktop|--gamescope)
        vals="640x480 800x600 1024x768 1280x960 1280x1024 off"
        ;;
      --gpu)
        vals="default discrete integrated llvmpipe name:"
        ;;
      --backend)
        vals="vk gl sw"
        ;;
      --debug)
        vals="perf diag trace visual wsi 1 2 3 4"
        ;;
      --hud)
        vals="full fps fps,lfb fps,frametimes,drawcalls,lfb off"
        ;;
      --log)
        vals="info debug trace warn off"
        ;;
      --msaa)
        vals="1 2 4 8"
        ;;
      --card)
        vals="VoodooGraphics VoodooRush Voodoo2 VoodooBanshee Voodoo3 Voodoo4 Voodoo5"
        ;;
      --crt)
        vals="off auto vga vga-4k arcade"
        ;;
      --variant|--flavor|--flavour)
        vals="$(_glide_wine_extract_game_variants "$cmd" | tr '\n' ' ')"
        ;;
      --preset|--ini|--config)
        if [[ "$eq_val" == */* || "$eq_val" == *.ini ]]; then
          mapfile -t COMPREPLY < <(compgen -f -- "$eq_val")
          return 0
        fi
        vals="$(_glide_wine_extract_ini_presets "$cmd" | tr '\n' ' ')"
        ;;
      --catalog)
        local cat_root=""
        if [[ -n "$repo_root" && -d "${repo_root}/docs/catalog/games" ]]; then
          cat_root="${repo_root}/docs/catalog/games"
        elif [[ -d "/usr/share/glide-ng/catalog/games" ]]; then
          cat_root="/usr/share/glide-ng/catalog/games"
        elif [[ -d "/usr/share/glide-ng/catalog" ]]; then
          cat_root="/usr/share/glide-ng/catalog"
        fi
        if [[ -n "$cat_root" ]]; then
          local d
          for d in "${cat_root}"/*; do
            [[ -d "$d" ]] && vals+="${vals:+ }$(basename "$d")"
          done
        fi
        ;;
      --game-dir|--prefix|--patch-dir|--media-dir|--game-media-dir)
        mapfile -t COMPREPLY < <(compgen -d -- "$eq_val")
        return 0
        ;;
      --cdimg|--install-cdimg|--log-file)
        mapfile -t COMPREPLY < <(compgen -f -- "$eq_val")
        return 0
        ;;
      *)
        return 0
        ;;
    esac
    if [[ "$cur" == --*=* ]]; then
      mapfile -t COMPREPLY < <(compgen -P "${eq_flag}=" -W "$vals" -- "$eq_val")
    else
      mapfile -t COMPREPLY < <(compgen -W "$vals" -- "$eq_val")
    fi
    return 0
  fi

  case "$prev" in
    -C|--game-dir|--prefix)
      mapfile -t COMPREPLY < <(compgen -d -- "$cur")
      return 0
      ;;
    --wrapper)
      local wvals
      wvals="$(_glide_wine_list_wrappers | tr '\n' ' ')"
      mapfile -t COMPREPLY < <(compgen -W "$wvals" -- "$cur")
      return 0
      ;;
    --ddraw)
      mapfile -t COMPREPLY < <(compgen -W "builtin cnc-ddraw dgvoodoo dxwrapper ddrawcompat" -- "$cur")
      return 0
      ;;
    --d3d)
      local d3dvals
      d3dvals="$(_glide_wine_list_d3d | tr '\n' ' ')"
      mapfile -t COMPREPLY < <(compgen -W "$d3dvals" -- "$cur")
      return 0
      ;;
    --runner)
      local rvals
      rvals="$(_glide_wine_list_runners | tr '\n' ' ')"
      mapfile -t COMPREPLY < <(compgen -W "$rvals" -- "$cur")
      return 0
      ;;
    --variant|--flavor|--flavour)
      local vvals
      vvals="$(_glide_wine_extract_game_variants "$cmd" | tr '\n' ' ')"
      mapfile -t COMPREPLY < <(compgen -W "$vvals" -- "$cur")
      return 0
      ;;
    --preset|--ini|--config)
      if [[ "$cur" == */* || "$cur" == *.ini ]]; then
        mapfile -t COMPREPLY < <(compgen -f -- "$cur")
        return 0
      fi
      local pvals
      pvals="$(_glide_wine_extract_ini_presets "$cmd" | tr '\n' ' ')"
      mapfile -t COMPREPLY < <(compgen -W "$pvals" -- "$cur")
      return 0
      ;;
  esac

  local actions="run shell sh cmd exec install patch setup conf reconfigure reg tricks winetricks winecfg regedit joy kill runners init doctor info"
  local wrappers
  wrappers="$(_glide_wine_list_wrappers | tr '\n' ' ') dgv"
  local opts="--wrapper= --ddraw= --no-ddraw --d3d= --no-d3d --runner= --list-runners --no-umu --arch= --prefix= --dll= --desktop --desktop= --gamescope --gamescope= --no-gamescope --winedebug= --no-cd --variant= --flavor= --flavour= --list-variants --preset= --ini= --config= --list-presets --gpu= --vk --vulkan --gl --gles --sw --software --backend= --exec --cd --no-patch --extract --media-dir= --game-media-dir= --cdimg= --install-cdimg= --patch-dir= --win-dir= --win-game-dir= --catalog= --force --no-symlink --game-dir= --debug --debug= --hud --hud= --perf --perf= --log --log= --log-file= --tag= --suffix= --console --trace= --snap= -w --windowed --uncap --msaa= --no-splash --card= --tmu-mem= --crt --crt= --dry-run --install-completion --enable-completion -h --help"

  if (( COMP_CWORD == 1 )); then
    if [[ "$cur" == -* ]]; then
      mapfile -t COMPREPLY < <(compgen -W "$opts" -- "$cur")
    else
      mapfile -t COMPREPLY < <(compgen -W "$actions $wrappers $opts" -- "$cur")
    fi
    return 0
  fi

  if [[ "$cur" == -* ]]; then
    mapfile -t COMPREPLY < <(compgen -W "$opts" -- "$cur")
    return 0
  fi

  local has_action=0 has_wrapper=0 i w
  for (( i = 1; i < COMP_CWORD; ++i )); do
    w="${COMP_WORDS[i]}"
    case "${w%%@*}" in
      run|shell|sh|cmd|exec|install|patch|setup|conf|reconfigure|reg|tricks|winetricks|winecfg|regedit|joy|kill|runners|init|doctor|info)
        [[ "$w" != *@* ]] && has_action=1
        ;;
      gng|glide-ng|nglide|ng|dgvoodoo|dgv|dgvoodoo-napalm|dgv-napalm|napalm|gxvk|native|none|stock)
        has_wrapper=1
        ;;
    esac
  done

  local suggestions=""
  (( ! has_action )) && suggestions+="$actions"
  (( ! has_wrapper )) && suggestions+="${suggestions:+ }$wrappers"
  if [[ -n "$suggestions" ]]; then
    mapfile -t COMPREPLY < <(compgen -W "$suggestions" -- "$cur")
    return 0
  fi
}

complete -o bashdefault -o default -F _glide_wine_complete glide-wine
