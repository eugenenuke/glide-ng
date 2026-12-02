# Win32 Glide wrapper resolution (WINEPATH + WINEDLLOVERRIDES) for glide-wine.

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

build_merged_winepath() {
  local parts=() d win_d
  for d in ${WRAPPER_DIRS[@]+"${WRAPPER_DIRS[@]}"}; do
    [[ -z "$d" ]] && continue
    win_d="$(to_win_path "$d")"
    [[ -n "$win_d" ]] && parts+=("$win_d")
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
