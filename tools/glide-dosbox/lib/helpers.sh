# Game hook helpers and pre-launch checks for glide-dosbox.

extract_patch() {
  local archive="${1:?extract_patch requires an archive path}"
  local dest="${2:-.}"

  if [[ ! -f "$archive" ]]; then
    echo "Error: patch archive not found: $archive" >&2
    return 1
  fi
  mkdir -p "$dest"

  local lower="${archive,,}"
  case "$lower" in
    *.tar.zst|*.tzst|*.tar.gz|*.tgz|*.tar.xz|*.txz|*.tar.bz2|*.tbz2|*.tar)
      tar -xf "$archive" -C "$dest"
      ;;
    *.zip)
      if command -v unzip >/dev/null 2>&1; then
        unzip -oq "$archive" -d "$dest"
      elif command -v 7z >/dev/null 2>&1; then
        7z x -y "-o${dest}" "$archive" >/dev/null
      elif command -v bsdtar >/dev/null 2>&1; then
        bsdtar -xf "$archive" -C "$dest"
      else
        echo "Error: no extractor found for .zip ($archive); install unzip, 7z, or bsdtar." >&2
        return 1
      fi
      ;;
    *.7z)
      if command -v 7z >/dev/null 2>&1; then
        7z x -y "-o${dest}" "$archive" >/dev/null
      else
        echo "Error: 7z not found for extracting $archive." >&2
        return 1
      fi
      ;;
    *.rar)
      if command -v unrar >/dev/null 2>&1; then
        unrar x -o+ -inul "$archive" "$dest/"
      elif command -v 7z >/dev/null 2>&1; then
        7z x -y "-o${dest}" "$archive" >/dev/null
      else
        echo "Error: unrar/7z not found for extracting $archive." >&2
        return 1
      fi
      ;;
    *.exe)
      local _helpers_dir _wise_extractor
      _helpers_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
      _wise_extractor="${_helpers_dir}/extract_wise.py"
      if command -v python3 >/dev/null 2>&1 && [[ -f "$_wise_extractor" ]]; then
        local rc=0
        python3 "$_wise_extractor" -q "$archive" "$dest" || rc=$?
        if (( rc == 0 )); then
          return 0
        elif (( rc != 2 )); then
          return "$rc"
        fi
      fi
      if command -v unzip >/dev/null 2>&1 && unzip -oq "$archive" -d "$dest" 2>/dev/null; then
        return 0
      elif command -v 7z >/dev/null 2>&1 && 7z x -y "-o${dest}" "$archive" >/dev/null 2>&1; then
        return 0
      fi
      echo "Error: unsupported .exe installer/archive '$archive' (not a recognized Wise or ZIP/7z SFX)." >&2
      return 1
      ;;
    *)
      echo "Error: unsupported archive format '$archive'." >&2
      return 1
      ;;
  esac
}

# Copy or extract files from a mounted disc directory or disc image (.iso/.cue/.bin/.mds/.mdf).
# Optional target arguments select specific top-level/relative paths or globs; when omitted, extracts the full disc.
extract_iso() {
  local src="${1:?extract_iso requires a source ISO/CUE image or directory}"
  local dest="${2:-.}"
  if (( $# >= 2 )); then
    shift 2
  else
    shift 1
  fi
  local targets=("$@")

  if [[ ! -e "$src" ]]; then
    echo "Error: disc source not found: $src" >&2
    return 1
  fi
  mkdir -p "$dest"

  if [[ -d "$src" ]]; then
    if (( ${#targets[@]} == 0 )); then
      cp -a "${src}/." "$dest/"
    else
      local t t_rel found parent_rel
      for t in "${targets[@]}"; do
        t_rel="${t#./}"
        t_rel="${t_rel#/}"
        found=""
        if [[ -e "${src}/${t_rel}" ]]; then
          found="${src}/${t_rel}"
        elif [[ "$t_rel" != */* ]]; then
          found="$(find "$src" -maxdepth 1 -iname "$t_rel" -print -quit 2>/dev/null || true)"
        else
          found="$(find "$src" -ipath "${src}/${t_rel}" -print -quit 2>/dev/null || true)"
        fi
        if [[ -z "$found" || ! -e "$found" ]]; then
          echo "Error: '${t}' not found in disc directory '$src'." >&2
          return 1
        fi
        if [[ "$t_rel" == */* ]]; then
          parent_rel="$(dirname "$t_rel")"
          mkdir -p "${dest}/${parent_rel}"
          cp -a "$found" "${dest}/${parent_rel}/"
        else
          cp -a "$found" "${dest}/"
        fi
      done
    fi
    chmod -R u+w -- "$dest" 2>/dev/null || true
    return 0
  fi

  if [[ ! -f "$src" ]]; then
    echo "Error: disc source is not a file or directory: $src" >&2
    return 1
  fi

  local lower="${src,,}"
  local sys_prefix="${GLIDE_NG_SYS_PREFIX:-/usr}"
  local dos_diag=""
  if [[ -n "${REPO_ROOT:-}" && -f "${REPO_ROOT}/scripts/dos_diag.py" ]]; then
    dos_diag="${REPO_ROOT}/scripts/dos_diag.py"
  elif [[ -f "${sys_prefix}/share/glide-ng/scripts/dos_diag.py" ]]; then
    dos_diag="${sys_prefix}/share/glide-ng/scripts/dos_diag.py"
  fi

  if [[ "$lower" == *.iso ]] && command -v 7z >/dev/null 2>&1; then
    local z_out=""
    if (( ${#targets[@]} == 0 )); then
      7z x -y "-o${dest}" "$src" >/dev/null || return 1
    else
      z_out="$(7z x -y -ssc- "-o${dest}" "$src" "${targets[@]}" 2>&1)" || {
        printf '%s\n' "$z_out" >&2
        return 1
      }
      if [[ "$z_out" == *"No files to process"* ]]; then
        echo "Error: requested file(s) (${targets[*]}) not found in ISO '$src'." >&2
        return 1
      fi
    fi
    chmod -R u+w -- "$dest" 2>/dev/null || true
    return 0
  fi

  if command -v python3 >/dev/null 2>&1 && [[ -n "$dos_diag" && -f "$dos_diag" ]]; then
    if (( ${#targets[@]} == 0 )); then
      python3 "$dos_diag" disc extract "$src" "*" --out "$dest" >/dev/null || return 1
    else
      local t
      for t in "${targets[@]}"; do
        python3 "$dos_diag" disc extract "$src" "$t" --out "$dest" >/dev/null || return 1
      done
    fi
    chmod -R u+w -- "$dest" 2>/dev/null || true
    return 0
  fi

  if [[ "$lower" == *.iso ]] && command -v bsdtar >/dev/null 2>&1; then
    if (( ${#targets[@]} == 0 )); then
      bsdtar -xf "$src" -C "$dest" || return 1
    else
      bsdtar -xf "$src" -C "$dest" "${targets[@]}" || return 1
    fi
    chmod -R u+w -- "$dest" 2>/dev/null || true
    return 0
  fi

  echo "Error: no supported ISO/disc extractor found for '$src' (install 'p7zip'/'7z', or run from repo with scripts/dos_diag.py)." >&2
  return 1
}

# Unpack an InstallShield 5 cabinet (e.g. DATA1.CAB) with unshield and flatten group wrapper directories into dest_dir.
extract_installshield() {
  local cab="${1:?extract_installshield requires an InstallShield cabinet path}"
  local dest="${2:-.}"
  if (( $# >= 2 )); then
    shift 2
  else
    shift 1
  fi
  local groups=("$@")

  if [[ ! -f "$cab" ]]; then
    echo "Error: InstallShield cabinet not found: $cab" >&2
    return 1
  fi
  if ! command -v unshield >/dev/null 2>&1; then
    echo "Error: 'unshield' is required to unpack '$cab' (install package 'unshield')." >&2
    return 1
  fi

  mkdir -p "$dest"
  local tmp_dir
  tmp_dir="$(mktemp -d)"

  if (( ${#groups[@]} == 0 )); then
    if ! unshield -L -d "$tmp_dir" x "$cab" >/dev/null; then
      rm -rf -- "$tmp_dir"
      return 1
    fi
  else
    local grp
    for grp in "${groups[@]}"; do
      if ! unshield -L -d "$tmp_dir" -g "$grp" x "$cab" >/dev/null; then
        rm -rf -- "$tmp_dir"
        return 1
      fi
    done
  fi

  local nullglob_was_set=0 extracted=0 entry
  shopt -q nullglob && nullglob_was_set=1
  shopt -s nullglob
  for entry in "${tmp_dir}"/*; do
    if [[ -d "$entry" ]]; then
      cp -a "${entry}/." "$dest/"
    else
      cp -a "$entry" "$dest/"
    fi
    extracted=$((extracted + 1))
  done
  (( ! nullglob_was_set )) && shopt -u nullglob
  rm -rf -- "$tmp_dir"

  if (( extracted == 0 )); then
    echo "Error: no files extracted from InstallShield cabinet '$cab'." >&2
    return 1
  fi
  chmod -R u+w -- "$dest" 2>/dev/null || true
}

backup_file() {
  local target="${1:?backup_file requires a file path}"
  if [[ ! -e "$target" ]]; then
    return 0
  fi
  local bak="${target}.bak"
  if [[ ! -e "$bak" ]]; then
    cp -p -- "$target" "$bak"
  fi
}

strip_glide_ovl() {
  local search_dir="${1:-.}"
  [[ -d "$search_dir" ]] || return 0
  local ovl
  while IFS= read -r -d '' ovl; do
    rm -f -- "$ovl"
    echo "[glide-dosbox] Removed local OVL: $ovl" >&2
  done < <(find "$search_dir" \( -path '*/logs' -o -path '*/.git' \) -prune -o \
    -type f -iname 'glide2x.ovl' -print0 2>/dev/null || true)
}

find_local_glide_ovls() {
  local search_dir="${1:-.}"
  [[ -d "$search_dir" ]] || return 0
  find "$search_dir" -maxdepth 3 \( -path '*/logs' -o -path '*/.git' \) -prune -o \
    -type f -iname 'glide2x.ovl' -print 2>/dev/null || true
}

warn_local_glide_ovl() {
  local search_dir="${1:-.}"
  local found
  found="$(find_local_glide_ovls "$search_dir")"
  if [[ -n "$found" ]]; then
    echo "Warning: local GLIDE2X.OVL found in game tree (DOS searches CWD before V:\\):" >&2
    while IFS= read -r path; do
      echo "  - $path" >&2
    done <<< "$found"
    echo "  Remove or run strip_glide_ovl so V:\\ pass-through GLIDE2X.OVL takes effect." >&2
  fi
}

# Parse both plain command arrays ("cd GAME" "GAME.EXE") and legacy (-c "cd GAME" -c "GAME.EXE").
extract_dos_commands() {
  local -n _out_ref="$1"
  shift
  _out_ref=()
  local i=1 argc="$#" item
  while (( i <= argc )); do
    item="${!i}"
    if [[ "$item" == "-c" ]]; then
      i=$((i + 1))
      if (( i <= argc )); then
        _out_ref+=("${!i}")
      fi
    elif [[ "${item,,}" == "-exit" || "${item,,}" == "--exit" ]]; then
      :
    else
      _out_ref+=("$item")
    fi
    i=$((i + 1))
  done
}

strip_trailing_autoexec_exit() {
  local -n _lines_ref="$1"
  while (( ${#_lines_ref[@]} > 0 )); do
    local n="${#_lines_ref[@]}"
    local last="${_lines_ref[n-1]}"
    last="${last#"${last%%[![:space:]]*}"}"
    last="${last%"${last##*[![:space:]]}"}"
    if [[ "${last,,}" == "exit" || "${last,,}" == "@exit" ]]; then
      unset "_lines_ref[$((n-1))]"
      _lines_ref=(${_lines_ref[@]+"${_lines_ref[@]}"})
    else
      break
    fi
  done
}

# Automatically prepend `call ` for .bat files and ambiguous extensionless commands
# so subsequent [autoexec] lines (such as `exit`) always execute after completion.
normalize_dos_command() {
  local raw="$1"
  local line="${raw#"${raw%%[![:space:]]*}"}"
  line="${line%"${line##*[![:space:]]}"}"
  [[ -z "$line" ]] && return 0

  local prefix_at="" body="$line"
  if [[ "$body" == @* ]]; then
    prefix_at="@"
    body="${body#@}"
    body="${body#"${body%%[![:space:]]*}"}"
  fi

  if [[ "$body" == ::* ]]; then
    printf '%s\n' "$line"
    return 0
  fi

  local tok=""
  if [[ "$body" == \"*\"* ]]; then
    tok="${body#\"}"
    tok="${tok%%\"*}"
  else
    tok="${body%%[[:space:]]*}"
  fi
  local low="${tok,,}"

  if [[ "$low" =~ ^[a-z]:$ ]]; then
    printf '%s\n' "$line"
    return 0
  fi

  case "$low" in
    *.exe|*.com)
      printf '%s\n' "$line"
      return 0
      ;;
    *.bat)
      printf '%scall %s\n' "$prefix_at" "$body"
      return 0
      ;;
    call|command|command.com|cd|cd\\*|cd/*|cd.*|chdir|md|mkdir|rd|rmdir|set|path|prompt|echo|cls|dir|ls|type|copy|xcopy|move|ren|rename|del|erase|attrib|ver|vol|date|time|mem|pause|rem|if|for|goto|shift|lh|loadhigh|exit|mount|imgmount|boot|config|cycles|mixer|intro|help|keyb|loadfix|rescan|subst|serial|parallel|imgmake)
      printf '%s\n' "$line"
      return 0
      ;;
  esac

  local base="${low##*/}"
  base="${base##*\\}"
  if [[ -n "$base" && "$base" != *.* ]]; then
    printf '%scall %s\n' "$prefix_at" "$body"
  else
    printf '%s\n' "$line"
  fi
}

format_cmd_preview() {
  local extracted=()
  extract_dos_commands extracted "$@"
  (( ${#extracted[@]} == 0 )) && return 0
  local out="${extracted[0]}" i
  for (( i = 1; i < ${#extracted[@]}; ++i )); do
    out+=" ; ${extracted[i]}"
  done
  printf '%s\n' "$out"
}
