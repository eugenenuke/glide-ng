# Win32 Glide wrapper resolution (WINEPATH + WINEDLLOVERRIDES) for glide-wine.

DDRAW_STAGED_LINKS=()
D3D_STAGED_LINKS=()

split_wrapper_spec() {
  local raw="$1"
  if [[ "$raw" == *@* ]]; then
    WRAPPER_SPEC_NAME="${raw%%@*}"
    WRAPPER_SPEC_VERSION="${raw#*@}"
  else
    WRAPPER_SPEC_NAME="$raw"
    WRAPPER_SPEC_VERSION=""
  fi
}

is_known_wrapper() {
  local raw="$1"
  local base="$raw" ver=""
  if [[ "$raw" == *@* ]]; then
    base="${raw%%@*}"
    ver="${raw#*@}"
    [[ -z "$ver" || "$ver" == */* ]] && return 1
  fi
  case "${base,,}" in
    gng|glide-ng|nglide|ng|dgvoodoo|dgv|dgvoodoo-napalm|dgv-napalm|napalm|gxvk)
      return 0
      ;;
    native|none|stock)
      [[ -z "$ver" ]] && return 0
      return 1
      ;;
    *)
      return 1
      ;;
  esac
}

normalize_wrapper() {
  local base="${1%%@*}"
  case "${base,,}" in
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
    gxvk)
      echo "gxvk"
      ;;
    native|none|stock)
      echo "native"
      ;;
    *)
      echo "Error: unknown Glide wrapper '$1' (expected gng, nglide, dgvoodoo, dgvoodoo-napalm, gxvk, or native; optional @version)." >&2
      exit 1
      ;;
  esac
}

wrapper_dir_has_glide_dlls() {
  local dir="$1"
  [[ -n "$dir" && -d "$dir" ]] || return 1
  find "$dir" -maxdepth 1 \( -type f -o -type l \) \( -iname 'glide.dll' -o -iname 'glide2x.dll' -o -iname 'glide3x.dll' \) -print -quit 2>/dev/null | grep -q .
}

resolve_wrapper_dll_dir() {
  local base="$1"
  if wrapper_dir_has_glide_dlls "$base"; then
    printf '%s\n' "$base"
    return 0
  fi
  if wrapper_dir_has_glide_dlls "${base}/x32"; then
    printf '%s\n' "${base}/x32"
    return 0
  fi
  return 1
}

wrapper_versions_dir_for() {
  case "$1" in
    gng)
      printf '%s\n' "${GNG_VERSIONS_DIR:-}"
      ;;
    nglide)
      printf '%s\n' "${NGLIDE_VERSIONS_DIR:-}"
      ;;
    dgvoodoo|dgvoodoo-napalm)
      printf '%s\n' "${DGVOODOO_VERSIONS_DIR:-}"
      ;;
    gxvk)
      printf '%s\n' "${GXVK_VERSIONS_DIR:-}"
      ;;
  esac
}

wrapper_default_version_for() {
  case "$1" in
    gng)
      printf '%s\n' "${GNG_DEFAULT_VERSION:-}"
      ;;
    nglide)
      printf '%s\n' "${NGLIDE_DEFAULT_VERSION:-}"
      ;;
    dgvoodoo|dgvoodoo-napalm)
      printf '%s\n' "${DGVOODOO_DEFAULT_VERSION:-}"
      ;;
    gxvk)
      printf '%s\n' "${GXVK_DEFAULT_VERSION:-}"
      ;;
  esac
}

list_wrapper_versions() {
  local canon="$1"
  local vdir
  vdir="$(wrapper_versions_dir_for "$canon")"
  [[ -n "$vdir" && -d "$vdir" ]] || return 0
  local d
  for d in "${vdir}"/*; do
    [[ -d "$d" ]] || continue
    if resolve_wrapper_dll_dir "$d" >/dev/null 2>&1; then
      basename -- "$d"
    fi
  done | LC_ALL=C sort -V
}

find_wrapper_version_dir() {
  local canon="$1" ver="$2"
  local vdir
  vdir="$(wrapper_versions_dir_for "$canon")"
  [[ -n "$vdir" && -d "$vdir" ]] || return 1
  local cand stripped="${ver#v}"
  for cand in "$ver" "v${stripped}" "$stripped"; do
    if [[ -d "${vdir}/${cand}" ]] && resolve_wrapper_dll_dir "${vdir}/${cand}" >/dev/null 2>&1; then
      printf '%s\n' "${vdir}/${cand}"
      return 0
    fi
  done
  return 1
}

resolve_wrapper() {
  local req="${1:-${DEFAULT_WRAPPER:-gng}}"
  [[ -z "$req" ]] && req="gng"

  split_wrapper_spec "$req"
  WRAPPER="$(normalize_wrapper "$WRAPPER_SPEC_NAME")"
  WRAPPER_VERSION="$WRAPPER_SPEC_VERSION"
  WRAPPER_TAG=""
  WRAPPER_DIRS=()
  WRAPPER_DLL_OVERRIDES=()

  case "$WRAPPER" in
    gng)
      WRAPPER_TAG="gng"
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    nglide)
      WRAPPER_TAG="nglide"
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    dgvoodoo)
      WRAPPER_TAG="dgv"
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    dgvoodoo-napalm)
      WRAPPER_TAG="dgv-napalm"
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    gxvk)
      WRAPPER_TAG="gxvk"
      WRAPPER_DLL_OVERRIDES=("glide,glide2x,glide3x=n")
      ;;
    native)
      WRAPPER_TAG="native"
      if [[ -n "$WRAPPER_VERSION" ]]; then
        echo "Error: wrapper 'native' does not support @version ('${req}')." >&2
        exit 1
      fi
      return 0
      ;;
  esac

  if [[ -n "$WRAPPER_VERSION" ]]; then
    local vroot="" dll_dir=""
    vroot="$(find_wrapper_version_dir "$WRAPPER" "$WRAPPER_VERSION" || true)"
    if [[ -z "$vroot" ]]; then
      local vdir avail
      vdir="$(wrapper_versions_dir_for "$WRAPPER")"
      avail="$(list_wrapper_versions "$WRAPPER" | tr '\n' ' ' | sed 's/[[:space:]]*$//')"
      if (( OPT_DRY_RUN )); then
        echo "[dry-run] Warning: wrapper version '${WRAPPER}@${WRAPPER_VERSION}' not found in ${vdir:-<unset>} (available: ${avail:-none})." >&2
        WRAPPER_TAG="${WRAPPER_TAG}-${WRAPPER_VERSION//[^A-Za-z0-9._-]/_}"
        return 0
      fi
      echo "Error: wrapper version '${WRAPPER}@${WRAPPER_VERSION}' not found in ${vdir:-<unset>} (available: ${avail:-none})." >&2
      exit 1
    fi
    dll_dir="$(resolve_wrapper_dll_dir "$vroot")"
    if [[ "$WRAPPER" == "dgvoodoo-napalm" ]]; then
      if [[ -d "${dll_dir}/Napalm" ]]; then
        WRAPPER_DIRS+=("${dll_dir}/Napalm")
      elif [[ -d "${vroot}/Napalm" ]]; then
        WRAPPER_DIRS+=("${vroot}/Napalm")
      fi
    fi
    WRAPPER_DIRS+=("$dll_dir")
    WRAPPER_TAG="${WRAPPER_TAG}-${WRAPPER_VERSION//[^A-Za-z0-9._-]/_}"
  else
    case "$WRAPPER" in
      gng)
        [[ -n "${GNG_WIN32_DIR:-}" ]] && WRAPPER_DIRS=("$GNG_WIN32_DIR")
        ;;
      nglide)
        [[ -n "${NGLIDE_DIR:-}" ]] && WRAPPER_DIRS=("$NGLIDE_DIR")
        ;;
      dgvoodoo)
        [[ -n "${DGVOODOO_DIR:-}" ]] && WRAPPER_DIRS=("$DGVOODOO_DIR")
        ;;
      dgvoodoo-napalm)
        [[ -n "${DGVOODOO_NAPALM_DIR:-}" ]] && WRAPPER_DIRS+=("$DGVOODOO_NAPALM_DIR")
        [[ -n "${DGVOODOO_DIR:-}" ]] && WRAPPER_DIRS+=("$DGVOODOO_DIR")
        ;;
      gxvk)
        [[ -n "${GXVK_DIR:-}" ]] && WRAPPER_DIRS=("$GXVK_DIR")
        ;;
    esac

    # Fallback to *_VERSIONS_DIR (default version, or latest sorted version)
    # when no direct directory is configured.
    if (( ${#WRAPPER_DIRS[@]} == 0 )); then
      local def_ver="" picked_ver="" vroot="" dll_dir=""
      def_ver="$(wrapper_default_version_for "$WRAPPER")"
      if [[ -n "$def_ver" ]]; then
        picked_ver="$def_ver"
      else
        picked_ver="$(list_wrapper_versions "$WRAPPER" | tail -n 1)"
      fi
      if [[ -n "$picked_ver" ]]; then
        vroot="$(find_wrapper_version_dir "$WRAPPER" "$picked_ver" || true)"
        if [[ -n "$vroot" ]]; then
          dll_dir="$(resolve_wrapper_dll_dir "$vroot")"
          if [[ "$WRAPPER" == "dgvoodoo-napalm" ]]; then
            if [[ -d "${dll_dir}/Napalm" ]]; then
              WRAPPER_DIRS+=("${dll_dir}/Napalm")
            elif [[ -d "${vroot}/Napalm" ]]; then
              WRAPPER_DIRS+=("${vroot}/Napalm")
            fi
          fi
          WRAPPER_DIRS+=("$dll_dir")
          WRAPPER_VERSION="$picked_ver"
        fi
      fi
    fi
  fi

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
    if wrapper_dir_has_glide_dlls "$d"; then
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
  for d in ${DDRAW_DIRS[@]+"${DDRAW_DIRS[@]}"} ${D3D_DIRS[@]+"${D3D_DIRS[@]}"}; do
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

# --- Direct3D translation layer (DXVK / D7VK with optional @version) ---

is_known_d3d() {
  local raw="$1"
  local base="$raw" ver=""
  if [[ "$raw" == *@* ]]; then
    base="${raw%%@*}"
    ver="${raw#*@}"
    [[ -z "$ver" || "$ver" == */* ]] && return 1
  fi
  case "${base,,}" in
    dxvk|d7vk)
      return 0
      ;;
    builtin|none|native|wined3d)
      [[ -z "$ver" ]] && return 0
      return 1
      ;;
    *)
      return 1
      ;;
  esac
}

normalize_d3d() {
  local base="${1%%@*}"
  case "${base,,}" in
    dxvk)
      echo "dxvk"
      ;;
    d7vk)
      echo "d7vk"
      ;;
    ""|builtin|none|native|wined3d)
      echo "builtin"
      ;;
    *)
      echo "Error: unknown Direct3D wrapper '$1' (expected builtin, dxvk, or d7vk; optional @version)." >&2
      exit 1
      ;;
  esac
}

d3d_dir_has_dlls() {
  local dir="$1"
  [[ -n "$dir" && -d "$dir" ]] || return 1
  find "$dir" -maxdepth 1 \( -type f -o -type l \) -iname '*.dll' -print -quit 2>/dev/null | grep -q .
}

resolve_d3d_dll_dir() {
  local base="$1"
  # 3dfx-era games are 32-bit Win32 PE: prefer x32/ when present, else top-level
  if d3d_dir_has_dlls "${base}/x32"; then
    printf '%s\n' "${base}/x32"
    return 0
  fi
  if d3d_dir_has_dlls "$base"; then
    printf '%s\n' "$base"
    return 0
  fi
  return 1
}

d3d_versions_dir_for() {
  case "$1" in
    dxvk) printf '%s\n' "${D3D_DXVK_VERSIONS_DIR:-}" ;;
    d7vk) printf '%s\n' "${D3D_D7VK_VERSIONS_DIR:-}" ;;
  esac
}

d3d_default_version_for() {
  case "$1" in
    dxvk) printf '%s\n' "${D3D_DXVK_DEFAULT_VERSION:-}" ;;
    d7vk) printf '%s\n' "${D3D_D7VK_DEFAULT_VERSION:-}" ;;
  esac
}

list_d3d_versions() {
  local canon="$1"
  local vdir
  vdir="$(d3d_versions_dir_for "$canon")"
  [[ -n "$vdir" && -d "$vdir" ]] || return 0
  local d
  for d in "${vdir}"/*; do
    [[ -d "$d" ]] || continue
    if resolve_d3d_dll_dir "$d" >/dev/null 2>&1; then
      basename -- "$d"
    fi
  done | LC_ALL=C sort -V
}

find_d3d_version_dir() {
  local canon="$1" ver="$2"
  local vdir
  vdir="$(d3d_versions_dir_for "$canon")"
  [[ -n "$vdir" && -d "$vdir" ]] || return 1
  local cand stripped="${ver#v}"
  for cand in "$ver" "v${stripped}" "$stripped"; do
    if [[ -d "${vdir}/${cand}" ]] && resolve_d3d_dll_dir "${vdir}/${cand}" >/dev/null 2>&1; then
      printf '%s\n' "${vdir}/${cand}"
      return 0
    fi
  done
  return 1
}

resolve_d3d() {
  local req="${1:-builtin}"
  local is_explicit="${2:-0}"

  split_wrapper_spec "$req"
  D3D="$(normalize_d3d "$WRAPPER_SPEC_NAME")"
  D3D_VERSION="$WRAPPER_SPEC_VERSION"
  D3D_LABEL="$D3D"
  D3D_DIRS=()
  D3D_DLL_OVERRIDES=()

  if [[ "$D3D" == "builtin" ]]; then
    if (( is_explicit )); then
      D3D_DLL_OVERRIDES=("d3d8,d3d9,d3d10core,d3d11,dxgi=b")
    fi
    return 0
  fi

  local resolved_dir="" ver_dir="" direct_dir="" def_ver=""
  case "$D3D" in
    dxvk) direct_dir="${D3D_DXVK_DIR:-}" ;;
    d7vk) direct_dir="${D3D_D7VK_DIR:-}" ;;
  esac

  if [[ -n "$D3D_VERSION" ]]; then
    ver_dir="$(find_d3d_version_dir "$D3D" "$D3D_VERSION" || true)"
    if [[ -n "$ver_dir" ]]; then
      resolved_dir="$(resolve_d3d_dll_dir "$ver_dir" || true)"
      D3D_VERSION="$(basename -- "$ver_dir")"
    fi
  else
    def_ver="$(d3d_default_version_for "$D3D")"
    if [[ -n "$def_ver" ]]; then
      ver_dir="$(find_d3d_version_dir "$D3D" "$def_ver" || true)"
      if [[ -n "$ver_dir" ]]; then
        resolved_dir="$(resolve_d3d_dll_dir "$ver_dir" || true)"
        D3D_VERSION="$(basename -- "$ver_dir")"
      fi
    fi
    if [[ -z "$resolved_dir" && -n "$direct_dir" ]]; then
      resolved_dir="$(resolve_d3d_dll_dir "$direct_dir" || true)"
    fi
    if [[ -z "$resolved_dir" ]]; then
      local latest_ver=""
      latest_ver="$(list_d3d_versions "$D3D" | tail -n 1 || true)"
      if [[ -n "$latest_ver" ]]; then
        ver_dir="$(find_d3d_version_dir "$D3D" "$latest_ver" || true)"
        if [[ -n "$ver_dir" ]]; then
          resolved_dir="$(resolve_d3d_dll_dir "$ver_dir" || true)"
          D3D_VERSION="$(basename -- "$ver_dir")"
        fi
      fi
    fi
  fi

  if [[ -z "$resolved_dir" || ! -d "$resolved_dir" ]]; then
    local avail=""
    avail="$(list_d3d_versions "$D3D" | tr '\n' ' ' | sed 's/ $//')"
    if (( OPT_DRY_RUN )); then
      echo "[dry-run] Warning: Direct3D wrapper '${req}' not found (D3D_DIR=${D3D_DIR:-<unset>}; available: ${avail:-none})." >&2
      return 0
    elif (( is_explicit )); then
      echo "Error: Direct3D wrapper '${req}' not found (D3D_DIR=${D3D_DIR:-<unset>}; available ${D3D} versions: ${avail:-none})." >&2
      exit 1
    else
      echo "Warning: Direct3D wrapper '${req}' unavailable; falling back to Wine builtin." >&2
      D3D="builtin"
      D3D_VERSION=""
      D3D_LABEL="builtin"
      D3D_DIRS=()
      D3D_DLL_OVERRIDES=()
      return 0
    fi
  fi

  [[ -n "$D3D_VERSION" ]] && D3D_LABEL="${D3D}@${D3D_VERSION}"
  D3D_DIRS=("$resolved_dir")

  local stems=() f base stem
  while IFS= read -r f; do
    [[ -n "$f" ]] || continue
    base="$(basename -- "$f")"
    stem="${base%.*}"
    stem="${stem,,}"
    case "$stem" in
      glide|glide2x|glide3x) continue ;;
    esac
    stems+=("$stem")
  done < <(find "$resolved_dir" -maxdepth 1 \( -type f -o -type l \) -iname '*.dll' 2>/dev/null | LC_ALL=C sort)

  if (( ${#stems[@]} > 0 )); then
    local IFS=','
    D3D_DLL_OVERRIDES=("${stems[*]}=n,b")
  fi
}

list_d3d_stage_entries() {
  local d3d_dir="$1"
  [[ -n "$d3d_dir" && -d "$d3d_dir" ]] || return 0
  local f base base_l
  local nullglob_was_set=0
  shopt -q nullglob && nullglob_was_set=1
  shopt -s nullglob
  for f in "${d3d_dir%/}"/*; do
    [[ -f "$f" || -L "$f" ]] || continue
    base="$(basename -- "$f")"
    base_l="${base,,}"
    case "$base_l" in
      glide.dll|glide2x.dll|glide3x.dll) continue ;;
      *.dll) printf '%s|%s\n' "$f" "$base" ;;
    esac
  done | LC_ALL=C sort -t'|' -k2,2
  (( ! nullglob_was_set )) && shopt -u nullglob
}

_is_managed_d3d_symlink_target() {
  local target="$1"
  [[ -n "$target" ]] || return 1
  local base
  for base in \
    "${D3D_DIR:-}" \
    "${D3D_DXVK_DIR:-}" \
    "${D3D_DXVK_VERSIONS_DIR:-}" \
    "${D3D_D7VK_DIR:-}" \
    "${D3D_D7VK_VERSIONS_DIR:-}"; do
    [[ -z "$base" ]] && continue
    base="${base%/}"
    if [[ "$target" == "${base}/"* ]]; then
      return 0
    fi
  done
  return 1
}

stage_d3d_symlinks() {
  local d3d_label="$1"
  local d3d_dir="$2"
  local stage_dir="$3"
  mkdir -p "$stage_dir"

  local src link_name existing target
  while IFS='|' read -r src link_name; do
    [[ -n "$src" && -n "$link_name" ]] || continue
    existing="$(_find_ci_entry_in_dir "$stage_dir" "$link_name")"
    if [[ -n "$existing" ]]; then
      target=""
      [[ -L "$existing" ]] && target="$(readlink "$existing" || true)"
      if [[ -L "$existing" ]] && { _is_managed_d3d_symlink_target "$target" || _is_managed_ddraw_symlink_target "$target"; }; then
        rm -f -- "$existing"
      else
        echo "Warning: existing file '${existing}' blocks staging '${link_name}' for Direct3D wrapper '${d3d_label}'." >&2
        continue
      fi
    fi
    ln -s -- "$src" "${stage_dir}/${link_name}"
    D3D_STAGED_LINKS+=("${stage_dir}/${link_name}")
  done < <(list_d3d_stage_entries "$d3d_dir")
}

cleanup_d3d_symlinks() {
  local f
  for f in ${D3D_STAGED_LINKS[@]+"${D3D_STAGED_LINKS[@]}"}; do
    if [[ -n "$f" && -L "$f" ]]; then
      rm -f -- "$f"
    fi
  done
  D3D_STAGED_LINKS=()
}
