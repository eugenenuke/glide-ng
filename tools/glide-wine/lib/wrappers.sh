# Win32 Glide wrapper resolution (WINEPATH + WINEDLLOVERRIDES) for glide-wine.

DDRAW_STAGED_LINKS=()

is_known_wrapper() {
  case "${1,,}" in
    gng|glide-ng|nglide|ng|dgvoodoo|dgv|dgvoodoo-napalm|dgv-napalm|napalm|native|none|stock)
      return 0
      ;;
    *)
      return 1
      ;;
  esac
}

normalize_wrapper() {
  case "${1,,}" in
    gng|glide-ng)
      echo "gng"
      ;;
    nglide|ng)
      echo "nglide"
      ;;
    dgvoodoo|dgv)
      echo "dgvoodoo"
      ;;
    dgvoodoo-napalm|dgv-napalm|napalm)
      echo "dgvoodoo-napalm"
      ;;
    native|none|stock)
      echo "native"
      ;;
    *)
      echo "Error: unknown Glide wrapper '$1' (expected gng, nglide, dgvoodoo, dgvoodoo-napalm, or native)." >&2
      exit 1
      ;;
  esac
}

resolve_wrapper() {
  local req="${1:-${DEFAULT_WRAPPER:-gng}}"
  [[ -z "$req" ]] && req="gng"

  WRAPPER="$(normalize_wrapper "$req")"
  WRAPPER_TAG=""
  WRAPPER_DIRS=()
  WRAPPER_DLL_OVERRIDES=()

  case "$WRAPPER" in
    gng)
      WRAPPER_TAG="gng"
      [[ -n "${GNG_WIN32_DIR:-}" ]] && WRAPPER_DIRS=("$GNG_WIN32_DIR")
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    nglide)
      WRAPPER_TAG="nglide"
      [[ -n "${NGLIDE_DIR:-}" ]] && WRAPPER_DIRS=("$NGLIDE_DIR")
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    dgvoodoo)
      WRAPPER_TAG="dgv"
      [[ -n "${DGVOODOO_DIR:-}" ]] && WRAPPER_DIRS=("$DGVOODOO_DIR")
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    dgvoodoo-napalm)
      WRAPPER_TAG="dgv-napalm"
      [[ -n "${DGVOODOO_NAPALM_DIR:-}" ]] && WRAPPER_DIRS+=("$DGVOODOO_NAPALM_DIR")
      [[ -n "${DGVOODOO_DIR:-}" ]] && WRAPPER_DIRS+=("$DGVOODOO_DIR")
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    native)
      WRAPPER_TAG="native"
      ;;
  esac

  [[ "$WRAPPER" == "native" ]] && return 0

  if (( ${#WRAPPER_DIRS[@]} == 0 )); then
    if (( OPT_DRY_RUN )); then
      echo "[dry-run] Warning: wrapper directory is unset for '${WRAPPER}' (check ${LAUNCHER_CONF})." >&2
      return 0
    fi
    echo "Error: wrapper directory is unset for '${WRAPPER}'. Configure it in ${LAUNCHER_CONF}." >&2
    exit 1
  fi

  local d any_dll=0
  for d in "${WRAPPER_DIRS[@]}"; do
    if [[ ! -d "$d" ]]; then
      if (( OPT_DRY_RUN )); then
        echo "[dry-run] Warning: wrapper directory missing for '${WRAPPER}': ${d}" >&2
        continue
      fi
      echo "Error: wrapper directory missing for '${WRAPPER}': ${d}" >&2
      exit 1
    fi
    if find "$d" -maxdepth 1 \( -type f -o -type l \) \( -iname 'glide.dll' -o -iname 'glide2x.dll' -o -iname 'glide3x.dll' \) -print -quit 2>/dev/null | grep -q .; then
      any_dll=1
    fi
  done

  if (( ! any_dll )); then
    if (( OPT_DRY_RUN )); then
      echo "[dry-run] Warning: no glide*.dll found inside wrapper directory for '${WRAPPER}' (${WRAPPER_DIRS[*]})." >&2
    else
      echo "Error: no glide.dll/glide2x.dll/glide3x.dll found inside wrapper directory for '${WRAPPER}' (${WRAPPER_DIRS[*]})." >&2
      exit 1
    fi
  fi
}

is_known_ddraw() {
  case "${1,,}" in
    ""|builtin|none|off|stock|wine|cnc-ddraw|cnc|cncddraw|dgvoodoo|dgv|dgv2|dxwrapper|dxw|ddrawcompat|ddc|compat)
      return 0
      ;;
    *)
      return 1
      ;;
  esac
}

normalize_ddraw() {
  case "${1,,}" in
    ""|builtin|none|off|stock|wine)
      echo "builtin"
      ;;
    cnc-ddraw|cnc|cncddraw)
      echo "cnc-ddraw"
      ;;
    dgvoodoo|dgv|dgv2)
      echo "dgvoodoo"
      ;;
    dxwrapper|dxw)
      echo "dxwrapper"
      ;;
    ddrawcompat|ddc|compat)
      echo "ddrawcompat"
      ;;
    *)
      echo "Error: unknown DirectDraw wrapper '$1' (expected builtin, cnc-ddraw, dgvoodoo, dxwrapper, or ddrawcompat)." >&2
      exit 1
      ;;
  esac
}

ddraw_dir_for() {
  case "$1" in
    cnc-ddraw)
      printf '%s\n' "${DDRAW_CNC_DIR:-}"
      ;;
    dgvoodoo)
      printf '%s\n' "${DDRAW_DGVOODOO_DIR:-}"
      ;;
    dxwrapper)
      printf '%s\n' "${DDRAW_DXWRAPPER_DIR:-}"
      ;;
    ddrawcompat)
      printf '%s\n' "${DDRAW_COMPAT_DIR:-}"
      ;;
  esac
}

resolve_ddraw() {
  local req="${1:-builtin}"
  local is_explicit="${2:-0}"

  DDRAW="$(normalize_ddraw "$req")"
  DDRAW_DIRS=()
  DDRAW_DLL_OVERRIDES=()

  if [[ "$DDRAW" == "builtin" ]]; then
    if (( is_explicit )); then
      DDRAW_DLL_OVERRIDES=("ddraw=b")
    fi
    return 0
  fi

  local dir=""
  dir="$(ddraw_dir_for "$DDRAW")"
  case "$DDRAW" in
    dgvoodoo)
      DDRAW_DLL_OVERRIDES=("ddraw,d3dimm=n,b")
      ;;
    cnc-ddraw|dxwrapper|ddrawcompat)
      DDRAW_DLL_OVERRIDES=("ddraw=n,b")
      ;;
  esac

  if [[ -z "$dir" || ! -d "$dir" ]]; then
    if (( OPT_DRY_RUN )); then
      echo "[dry-run] Warning: DirectDraw wrapper directory missing or unset for '${DDRAW}' (${dir:-<unset>})." >&2
      return 0
    elif (( is_explicit )); then
      echo "Error: DirectDraw wrapper directory missing or unset for '${DDRAW}' (${dir:-<unset>}; configure DDRAW_DIR in ${LAUNCHER_CONF:-wine-launcher.conf})." >&2
      exit 1
    else
      echo "Warning: DirectDraw wrapper '${DDRAW}' unavailable (${dir:-<unset>}); falling back to Wine builtin." >&2
      DDRAW="builtin"
      DDRAW_DIRS=()
      DDRAW_DLL_OVERRIDES=()
      return 0
    fi
  fi

  if ! find "$dir" -maxdepth 1 \( -type f -o -type l \) -iname 'ddraw.dll' -print -quit 2>/dev/null | grep -q .; then
    if (( OPT_DRY_RUN )); then
      echo "[dry-run] Warning: ddraw.dll not found inside DirectDraw wrapper directory for '${DDRAW}' (${dir})." >&2
      DDRAW_DIRS=("$dir")
      return 0
    elif (( is_explicit )); then
      echo "Error: ddraw.dll not found inside DirectDraw wrapper directory for '${DDRAW}' (${dir})." >&2
      exit 1
    else
      echo "Warning: DirectDraw wrapper '${DDRAW}' unavailable (ddraw.dll not found in ${dir}); falling back to Wine builtin." >&2
      DDRAW="builtin"
      DDRAW_DIRS=()
      DDRAW_DLL_OVERRIDES=()
      return 0
    fi
  fi

  DDRAW_DIRS=("$dir")

  if find "$dir" -maxdepth 1 \( -type f -o -type l \) \( -iname 'glide.dll' -o -iname 'glide2x.dll' -o -iname 'glide3x.dll' \) -print -quit 2>/dev/null | grep -q .; then
    echo "Warning: DirectDraw directory '${dir}' contains glide*.dll; keep Glide DLLs out of ddraw directories to avoid shadowing glide-ng." >&2
  fi
}

build_merged_winepath() {
  local parts=() d win_d seen_p already
  for d in ${WRAPPER_DIRS[@]+"${WRAPPER_DIRS[@]}"}; do
    [[ -z "$d" ]] && continue
    win_d="$(to_win_path "$d")"
    [[ -n "$win_d" ]] && parts+=("$win_d")
  done
  for d in ${DDRAW_DIRS[@]+"${DDRAW_DIRS[@]}"}; do
    [[ -z "$d" ]] && continue
    win_d="$(to_win_path "$d")"
    [[ -z "$win_d" ]] && continue
    already=0
    for seen_p in ${parts[@]+"${parts[@]}"}; do
      if [[ "$seen_p" == "$win_d" ]]; then
        already=1
        break
      fi
    done
    (( ! already )) && parts+=("$win_d")
  done
  if [[ -n "${CLI_WINEPATH:-}" ]]; then
    parts+=("$CLI_WINEPATH")
  fi
  (( ${#parts[@]} == 0 )) && return 0
  local IFS=';'
  printf '%s\n' "${parts[*]}"
}

build_merged_dll_overrides() {
  local raw_items=() item
  for item in "$@"; do
    item="${item#;}"
    item="${item%;}"
    [[ -n "$item" ]] && raw_items+=("$item")
  done
  if [[ -n "${CLI_WINEDLLOVERRIDES:-}" ]]; then
    item="${CLI_WINEDLLOVERRIDES#;}"
    item="${item%;}"
    [[ -n "$item" ]] && raw_items+=("$item")
  fi
  (( ${#raw_items[@]} == 0 )) && return 0

  local out_lhs=() out_modes=() out_is_kv=()
  local seg lhs mode d d_norm i prev_d prev_norm conflict
  local -a segs new_dlls new_norms prev_dlls kept_dlls

  for item in "${raw_items[@]}"; do
    IFS=';' read -r -a segs <<< "$item"
    for seg in "${segs[@]}"; do
      [[ -z "$seg" ]] && continue
      if [[ "$seg" != *=* ]]; then
        out_lhs+=("$seg")
        out_modes+=("")
        out_is_kv+=(0)
        continue
      fi

      lhs="${seg%%=*}"
      mode="${seg#*=}"
      IFS=',' read -r -a new_dlls <<< "$lhs"
      new_norms=()
      for d in "${new_dlls[@]}"; do
        d="${d#"${d%%[![:space:]]*}"}"
        d="${d%"${d##*[![:space:]]}"}"
        [[ -z "$d" ]] && continue
        d_norm="${d,,}"
        d_norm="${d_norm%.dll}"
        new_norms+=("$d_norm")
      done
      (( ${#new_norms[@]} == 0 )) && continue

      # Last-wins deduplication across comma-separated DLL names on the LHS.
      for (( i = 0; i < ${#out_lhs[@]}; ++i )); do
        (( out_is_kv[i] )) || continue
        [[ -z "${out_lhs[i]}" ]] && continue
        IFS=',' read -r -a prev_dlls <<< "${out_lhs[i]}"
        kept_dlls=()
        for prev_d in "${prev_dlls[@]}"; do
          [[ -z "$prev_d" ]] && continue
          prev_norm="${prev_d,,}"
          prev_norm="${prev_norm%.dll}"
          conflict=0
          for d_norm in "${new_norms[@]}"; do
            if [[ "$prev_norm" == "$d_norm" ]]; then
              conflict=1
              break
            fi
          done
          (( ! conflict )) && kept_dlls+=("$prev_d")
        done
        if (( ${#kept_dlls[@]} > 0 )); then
          local _saved_ifs="$IFS"
          IFS=','
          out_lhs[i]="${kept_dlls[*]}"
          IFS="$_saved_ifs"
        else
          out_lhs[i]=""
        fi
      done

      out_lhs+=("$lhs")
      out_modes+=("$mode")
      out_is_kv+=(1)
    done
  done

  local parts=()
  for (( i = 0; i < ${#out_lhs[@]}; ++i )); do
    [[ -z "${out_lhs[i]}" ]] && continue
    if (( out_is_kv[i] )); then
      parts+=("${out_lhs[i]}=${out_modes[i]}")
    else
      parts+=("${out_lhs[i]}")
    fi
  done
  (( ${#parts[@]} == 0 )) && return 0
  local IFS=';'
  printf '%s\n' "${parts[*]}"
}

resolve_ddraw_stage_dir() {
  local exec_cwd="$1"
  local cmd0="${2:-}"
  cmd0="${cmd0//\\//}"

  if [[ "$cmd0" =~ ^[Cc]:/(.*)$ && -n "${WINE_PREFIX:-}" ]]; then
    local rel="${BASH_REMATCH[1]}" cand
    if [[ "$rel" == */* ]]; then
      cand="${WINE_PREFIX}/drive_c/${rel%/*}"
    else
      cand="${WINE_PREFIX}/drive_c"
    fi
    if [[ -d "$cand" ]]; then
      printf '%s\n' "$cand"
      return 0
    fi
  elif [[ "$cmd0" == */* && ! "$cmd0" =~ ^[A-Za-z]:/ ]]; then
    local cand="${exec_cwd}/${cmd0%/*}"
    if [[ -d "$cand" ]]; then
      printf '%s\n' "$cand"
      return 0
    fi
  fi

  printf '%s\n' "$exec_cwd"
}

ddraw_game_config_name() {
  case "$1" in
    cnc-ddraw)
      echo "ddraw.ini"
      ;;
    dgvoodoo)
      echo "dgVoodoo.conf"
      ;;
    dxwrapper)
      echo "dxwrapper.ini"
      ;;
    ddrawcompat)
      echo "DDrawCompat.ini"
      ;;
  esac
}

_find_ci_entry_in_dir() {
  local dir="$1" name="$2"
  [[ -n "$dir" && -d "$dir" ]] || return 0
  local nullglob_was_set=0
  shopt -q nullglob && nullglob_was_set=1
  shopt -s nullglob
  local f base name_l="${name,,}" found=""
  for f in "${dir%/}"/*; do
    base="$(basename -- "$f")"
    if [[ "${base,,}" == "$name_l" ]]; then
      found="$f"
      break
    fi
  done
  (( ! nullglob_was_set )) && shopt -u nullglob
  [[ -n "$found" ]] && printf '%s\n' "$found"
  return 0
}

list_ddraw_stage_entries() {
  local ddraw_name="$1"
  local ddraw_dir="$2"
  [[ -n "$ddraw_dir" && -d "$ddraw_dir" ]] || return 0

  local -a entries=()
  local provided_cfg_l="" cfg_name="" game_cfg="" cfg_base=""
  cfg_name="$(ddraw_game_config_name "$ddraw_name")"
  if [[ -n "$cfg_name" && -n "${GAME_DIR:-}" && -d "$GAME_DIR" ]]; then
    game_cfg="$(_find_ci_entry_in_dir "$GAME_DIR" "$cfg_name")"
    if [[ -n "$game_cfg" && -f "$game_cfg" ]]; then
      cfg_base="$(basename -- "$game_cfg")"
      provided_cfg_l="${cfg_base,,}"
      entries+=("${game_cfg}|${cfg_base}")
    fi
  fi

  local nullglob_was_set=0
  shopt -q nullglob && nullglob_was_set=1
  shopt -s nullglob
  local f base base_l
  for f in "${ddraw_dir%/}"/*; do
    base="$(basename -- "$f")"
    base_l="${base,,}"
    if [[ -d "$f" ]]; then
      if [[ "$base_l" == "shaders" ]]; then
        entries+=("${f}|${base}")
      fi
      continue
    fi
    [[ -f "$f" ]] || continue
    case "$base_l" in
      glide.dll|glide2x.dll|glide3x.dll)
        continue
        ;;
      *.dll)
        entries+=("${f}|${base}")
        ;;
      *.sample)
        continue
        ;;
      *.ini|*.conf)
        [[ -n "$provided_cfg_l" && "$base_l" == "$provided_cfg_l" ]] && continue
        entries+=("${f}|${base}")
        ;;
    esac
  done
  (( ! nullglob_was_set )) && shopt -u nullglob

  if (( ${#entries[@]} > 0 )); then
    printf '%s\n' "${entries[@]}" | LC_ALL=C sort -t'|' -k2,2
  fi
  return 0
}

_is_managed_ddraw_symlink_target() {
  local target="$1"
  [[ -n "$target" ]] || return 1
  local base
  for base in \
    "${DDRAW_DIR:-}" \
    "${DDRAW_CNC_DIR:-}" \
    "${DDRAW_DGVOODOO_DIR:-}" \
    "${DDRAW_DXWRAPPER_DIR:-}" \
    "${DDRAW_COMPAT_DIR:-}" \
    "${GAME_DIR:-}"; do
    [[ -z "$base" ]] && continue
    base="${base%/}"
    if [[ "$target" == "${base}/"* ]]; then
      return 0
    fi
  done
  return 1
}

stage_ddraw_symlinks() {
  local ddraw_name="$1"
  local ddraw_dir="$2"
  local stage_dir="$3"
  mkdir -p "$stage_dir"

  local src link_name existing target
  while IFS='|' read -r src link_name; do
    [[ -n "$src" && -n "$link_name" ]] || continue
    existing="$(_find_ci_entry_in_dir "$stage_dir" "$link_name")"
    if [[ -n "$existing" ]]; then
      target=""
      if [[ -L "$existing" ]]; then
        target="$(readlink "$existing" || true)"
      fi
      if [[ -L "$existing" ]] && _is_managed_ddraw_symlink_target "$target"; then
        rm -f -- "$existing"
      else
        if [[ "${link_name,,}" == *.dll ]]; then
          echo "Warning: existing file '${existing}' blocks staging '${link_name}' for DirectDraw wrapper '${ddraw_name}'." >&2
        fi
        continue
      fi
    fi
    ln -s -- "$src" "${stage_dir}/${link_name}"
    DDRAW_STAGED_LINKS+=("${stage_dir}/${link_name}")
  done < <(list_ddraw_stage_entries "$ddraw_name" "$ddraw_dir")
}

cleanup_ddraw_symlinks() {
  local f
  for f in ${DDRAW_STAGED_LINKS[@]+"${DDRAW_STAGED_LINKS[@]}"}; do
    if [[ -n "$f" && -L "$f" ]]; then
      rm -f -- "$f"
    fi
  done
  DDRAW_STAGED_LINKS=()
}
