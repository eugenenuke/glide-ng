# Game hook helpers, path/registry translators, and pre-launch checks for glide-wine.

to_win_path() {
  local p="${1:-}"
  [[ -z "$p" ]] && return 0

  if [[ "$p" =~ ^[A-Za-z]:[\\/] ]]; then
    printf '%s\n' "${p//\//\\}"
    return 0
  fi

  local had_trailing_slash=0
  [[ "$p" == */ && "$p" != "/" ]] && had_trailing_slash=1

  local base="${GAME_DIR:-$PWD}"
  if [[ "$p" != /* ]]; then
    while [[ "$p" == ./* ]]; do
      p="${p#./}"
    done
    if [[ "$p" == "." || -z "$p" ]]; then
      p="${base%/}"
    else
      p="${base%/}/${p}"
    fi
  fi

  while [[ "$p" == *"//"* ]]; do
    p="${p//\/\//\/}"
  done
  while [[ "$p" == *"/./"* ]]; do
    p="${p//\/.\//\/}"
  done
  while [[ "$p" == */. ]]; do
    p="${p%/.}"
  done

  if (( had_trailing_slash )) && [[ "$p" != */ ]]; then
    p="${p}/"
  fi

  printf 'Z:%s\n' "${p//\//\\}"
}

to_win_path_spec() {
  local spec="${1:-}"
  [[ -z "$spec" ]] && return 0
  if [[ "$spec" == *@* ]]; then
    local base="${spec%%@*}"
    local suffix="@${spec#*@}"
    printf '%s%s\n' "$(to_win_path "$base")" "$suffix"
  else
    to_win_path "$spec"
  fi
}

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
    *.cab)
      if command -v cabextract >/dev/null 2>&1; then
        cabextract -q -d "$dest" "$archive"
      elif command -v 7z >/dev/null 2>&1; then
        7z x -y "-o${dest}" "$archive" >/dev/null
      else
        echo "Error: cabextract/7z not found for extracting $archive." >&2
        return 1
      fi
      ;;
    *)
      echo "Error: unsupported archive format '$archive'." >&2
      return 1
      ;;
  esac
}

extract_inno() {
  local exe="${1:?extract_inno requires an installer executable}"
  local dest="${2:-.}"
  if (( $# >= 2 )); then
    shift 2
  else
    shift 1
  fi
  if [[ ! -f "$exe" ]]; then
    echo "Error: installer executable not found: $exe" >&2
    return 1
  fi
  local inno=""
  inno="$(command -v innoextract 2>/dev/null || true)"
  [[ -z "$inno" && -x "${HOME}/bin/innoextract" ]] && inno="${HOME}/bin/innoextract"
  if [[ -z "$inno" || ! -x "$inno" ]]; then
    echo "Error: 'innoextract' is required to unpack '$exe'." >&2
    return 1
  fi
  mkdir -p "$dest"
  "$inno" --silent --exclude-temp -d "$dest" "$@" "$exe"
}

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
    if ! unshield -R -d "$tmp_dir" x "$cab" >/dev/null; then
      rm -rf -- "$tmp_dir"
      return 1
    fi
  else
    local grp
    for grp in "${groups[@]}"; do
      if ! unshield -R -d "$tmp_dir" -g "$grp" x "$cab" >/dev/null; then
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

extract_iso() {
  local img="${1:?extract_iso requires an ISO/IMG path}"
  local dest="${2:-.}"
  if (( $# >= 2 )); then
    shift 2
  else
    shift 1
  fi
  local filters=("$@")

  if [[ ! -f "$img" ]]; then
    echo "Error: disc image not found: $img" >&2
    return 1
  fi
  if ! command -v python3 >/dev/null 2>&1; then
    echo "Error: 'python3' is required to extract disc image '$img'." >&2
    return 1
  fi

  mkdir -p "$dest"
  python3 - "$img" "$dest" "${filters[@]}" <<'PY'
import os
import struct
import sys

img_path = sys.argv[1]
dest_dir = sys.argv[2]
filters = {arg.rstrip("/\\").lower() for arg in sys.argv[3:] if arg}


def read_sector_raw(f, sec_sz, data_off, lba):
    f.seek(lba * sec_sz + data_off)
    return f.read(2048)


def detect_layout(f):
    for sec_sz, data_off in ((2048, 0), (2352, 16), (2352, 24)):
        pvd = None
        joliet = None
        for lba in range(16, 64):
            vd = read_sector_raw(f, sec_sz, data_off, lba)
            if len(vd) < 2048 or vd[0] == 255:
                break
            if vd[1:6] != b"CD001":
                if lba == 16:
                    break
                continue
            if vd[0] == 1 and pvd is None:
                pvd = vd
            elif vd[0] == 2 and vd[88:91] in (b"%/@", b"%/C", b"%/E") and joliet is None:
                joliet = vd
        if pvd is not None:
            return sec_sz, data_off, (joliet if joliet is not None else pvd), (joliet is not None)
    raise RuntimeError(f"Not a valid ISO9660 image (2048/2352): {img_path}")


def read_sectors(f, sec_sz, data_off, start_lba, total_bytes):
    n_secs = (total_bytes + 2047) // 2048
    if n_secs <= 0:
        return b""
    f.seek(start_lba * sec_sz)
    raw = f.read(n_secs * sec_sz)
    if sec_sz == 2048 and data_off == 0:
        return raw[:total_bytes]
    mv = memoryview(raw)
    chunks = [
        bytes(mv[i * sec_sz + data_off : i * sec_sz + data_off + 2048])
        for i in range(len(raw) // sec_sz)
    ]
    return b"".join(chunks)[:total_bytes]


def clean_name(raw_bytes, is_joliet):
    if is_joliet:
        return raw_bytes.decode("utf-16-be", "replace").split(";", 1)[0]
    name = raw_bytes.decode("latin-1", "replace").split(";", 1)[0]
    if name == name.upper():
        name = name.lower()
    return name


def iter_dir(f, sec_sz, data_off, dir_lba, dir_len, is_joliet):
    data = read_sectors(f, sec_sz, data_off, dir_lba, dir_len)
    off = 0
    limit = min(dir_len, len(data))
    while off < limit:
        rec_len = data[off]
        if rec_len == 0:
            off = ((off // 2048) + 1) * 2048
            continue
        if off + rec_len > limit:
            break
        lba = struct.unpack_from("<I", data, off + 2)[0]
        size = struct.unpack_from("<I", data, off + 10)[0]
        flags = data[off + 25]
        nlen = data[off + 32]
        raw_name = data[off + 33 : off + 33 + nlen]
        off += rec_len
        if raw_name in (b"\x00", b"\x01"):
            continue
        # Skip ISO 9660 Associated / Apple resource fork entries on hybrid discs.
        if flags & 0x04:
            continue
        name = clean_name(raw_name, is_joliet)
        if not name or name in (".", "..") or "/" in name or "\\" in name:
            continue
        yield name, lba, size, bool(flags & 2)


def extract_file(f, sec_sz, data_off, start_lba, size, out_path):
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as fw:
        remaining = size
        cur_lba = start_lba
        while remaining > 0:
            take = min(remaining, 256 * 2048)
            chunk = read_sectors(f, sec_sz, data_off, cur_lba, take)
            if not chunk:
                raise RuntimeError(f"Unexpected EOF reading {out_path}")
            fw.write(chunk)
            written = len(chunk)
            remaining -= written
            cur_lba += (written + 2047) // 2048


def walk_extract(f, sec_sz, data_off, dir_lba, dir_len, out_dir, active_filters, is_joliet):
    count = 0
    for name, lba, size, is_dir in iter_dir(f, sec_sz, data_off, dir_lba, dir_len, is_joliet):
        if active_filters and name.lower() not in active_filters:
            continue
        target = os.path.join(out_dir, name)
        if is_dir:
            os.makedirs(target, exist_ok=True)
            count += walk_extract(f, sec_sz, data_off, lba, size, target, None, is_joliet)
        else:
            extract_file(f, sec_sz, data_off, lba, size, target)
            count += 1
    return count


with open(img_path, "rb") as f:
    sec_sz, data_off, vd, is_joliet = detect_layout(f)
    root_rec = vd[156:190]
    root_lba = struct.unpack_from("<I", root_rec, 2)[0]
    root_len = struct.unpack_from("<I", root_rec, 10)[0]
    extracted = walk_extract(f, sec_sz, data_off, root_lba, root_len, dest_dir, filters or None, is_joliet)
    if extracted == 0:
        raise SystemExit(f"Error: no matching files extracted from '{img_path}'.")
PY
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

write_crlf_file() {
  local dest="${1:?write_crlf_file requires a destination file path}"
  mkdir -p "$(dirname "$dest")"
  local line
  {
    while IFS= read -r line || [[ -n "$line" ]]; do
      line="${line%$'\r'}"
      printf '%s\r\n' "$line"
    done
  } > "$dest"
}

detect_prefix_arch() {
  local prefix_dir="${1:-}"
  [[ -n "$prefix_dir" && -f "${prefix_dir}/system.reg" ]] || return 0
  local line
  while IFS= read -r line; do
    case "$line" in
      "#arch=win32"*)
        echo "win32"
        return 0
        ;;
      "#arch=win64"*)
        echo "win64"
        return 0
        ;;
    esac
  done < <(head -n 20 "${prefix_dir}/system.reg" 2>/dev/null || true)
}

find_local_glide_dlls() {
  local prefix_dir="${1:-}"
  local exec_cwd="${2:-}"
  local search_dirs=() dir d norm
  local seen=""

  for dir in "$exec_cwd" "${prefix_dir}/drive_c/windows/system32" "${prefix_dir}/drive_c/windows/syswow64"; do
    [[ -n "$dir" && -d "$dir" ]] || continue
    norm="$(cd -P "$dir" 2>/dev/null && pwd || echo "$dir")"
    if [[ ":$seen:" != *":${norm}:"* ]]; then
      seen="${seen}:${norm}"
      search_dirs+=("$dir")
    fi
  done

  for d in ${search_dirs[@]+"${search_dirs[@]}"}; do
    find "$d" -maxdepth 1 \( -type f -o -type l \) \
      \( -iname 'glide.dll' -o -iname 'glide2x.dll' -o -iname 'glide3x.dll' -o -iname 'sst1init.dll' -o -iname 'fxmemmap.vxd' \) \
      -print 2>/dev/null || true
  done
}

warn_local_glide_dlls() {
  local prefix_dir="${1:-}"
  local exec_cwd="${2:-}"
  local found
  found="$(find_local_glide_dlls "$prefix_dir" "$exec_cwd")"
  if [[ -n "$found" ]]; then
    echo "Warning: local Glide DLL found (Windows searches CWD / system dirs before WINEPATH):" >&2
    local path
    while IFS= read -r path; do
      [[ -n "$path" ]] && echo "  - $path" >&2
    done <<< "$found"
    echo "  Remove or run strip_glide_dlls so WINEPATH wrapper injection takes effect." >&2
  fi
}

strip_glide_dlls() {
  local recursive=0
  if [[ "${1:-}" == "-r" || "${1:-}" == "--recursive" ]]; then
    recursive=1
    shift
  fi
  local search_dir="${1:-.}"
  [[ -d "$search_dir" ]] || return 0
  local find_depth=(-maxdepth 1)
  (( recursive )) && find_depth=()
  local dll
  while IFS= read -r -d '' dll; do
    rm -f -- "$dll"
    echo "[glide-wine] Removed local DLL: $dll" >&2
  done < <(find "$search_dir" "${find_depth[@]}" \( -type f -o -type l \) \
    \( -iname 'glide.dll' -o -iname 'glide2x.dll' -o -iname 'glide3x.dll' -o -iname 'sst1init.dll' \) \
    -print0 2>/dev/null || true)
}

merge_tree_ci() {
  local src="${1:?merge_tree_ci requires source directory}"
  local dest="${2:?merge_tree_ci requires destination directory}"
  if [[ ! -d "$src" ]]; then
    echo "Error: source directory not found: $src" >&2
    return 1
  fi
  mkdir -p "$dest"
  python3 - "$src" "$dest" <<'PY'
import os
import shutil
import stat
import sys

src_root = os.path.abspath(sys.argv[1])
dest_root = os.path.abspath(sys.argv[2])


def resolve_ci(base_dir, name, is_dir):
    want = name.lower()
    try:
        for entry in os.listdir(base_dir):
            if entry.lower() == want:
                cand = os.path.join(base_dir, entry)
                if is_dir and os.path.isdir(cand):
                    return cand
                if not is_dir and os.path.isfile(cand):
                    return cand
    except FileNotFoundError:
        pass
    return os.path.join(base_dir, name)


def ensure_writable(path):
    try:
        st = os.stat(path).st_mode
        os.chmod(path, st | stat.S_IWUSR | stat.S_IRUSR)
    except OSError:
        pass


for cur_src, dirs, files in os.walk(src_root):
    rel = os.path.relpath(cur_src, src_root)
    cur_dest = dest_root
    if rel != ".":
        for part in rel.split(os.sep):
            cur_dest = resolve_ci(cur_dest, part, is_dir=True)
            os.makedirs(cur_dest, exist_ok=True)
            ensure_writable(cur_dest)
    for d in dirs:
        d_dest = resolve_ci(cur_dest, d, is_dir=True)
        os.makedirs(d_dest, exist_ok=True)
        ensure_writable(d_dest)
    for fn in files:
        s_file = os.path.join(cur_src, fn)
        d_file = resolve_ci(cur_dest, fn, is_dir=False)
        ensure_writable(d_file)
        shutil.copyfile(s_file, d_file)
        ensure_writable(d_file)
PY
}

set_ini_key() {
  local ini_file="${1:?set_ini_key requires INI path}"
  local section="${2:?set_ini_key requires section name}"
  local key="${3:?set_ini_key requires key name}"
  local value="${4-}"

  mkdir -p "$(dirname "$ini_file")"
  python3 - "$ini_file" "$section" "$key" "$value" <<'PY'
import os
import sys

ini_path, target_sec, target_key, new_val = sys.argv[1:5]
sec_low = target_sec.lower()
key_low = target_key.lower()

if os.path.exists(ini_path):
    raw = open(ini_path, "rb").read()
    newline = "\r\n" if b"\r\n" in raw or not raw else "\n"
    lines = raw.decode("utf-8", "replace").splitlines()
else:
    newline = "\r\n"
    lines = []

out = []
in_target = False
found_section = False
replaced_key = False

for ln in lines:
    stripped = ln.strip()
    if stripped.startswith("[") and stripped.endswith("]"):
        if in_target and not replaced_key:
            out.append(f"{target_key}={new_val}")
            replaced_key = True
        sec_name = stripped[1:-1].strip().lower()
        in_target = (sec_name == sec_low)
        if in_target:
            found_section = True
        out.append(ln)
        continue
    if in_target and not stripped.startswith((";", "#")) and "=" in ln:
        k = ln.split("=", 1)[0].strip().lower()
        if k == key_low:
            if not replaced_key:
                out.append(f"{target_key}={new_val}")
                replaced_key = True
            continue
    out.append(ln)

if in_target and not replaced_key:
    out.append(f"{target_key}={new_val}")
    replaced_key = True

if not found_section:
    if out and out[-1] != "":
        out.append("")
    out.append(f"[{target_sec}]")
    out.append(f"{target_key}={new_val}")

with open(ini_path, "wb") as fw:
    fw.write((newline.join(out) + newline).encode("utf-8"))
PY
}

setup_fake_cd() {
  local prefix="${1:?setup_fake_cd requires WINEPREFIX}"
  local drive="${2:-d}"
  local src_dir="${3:?setup_fake_cd requires source directory}"
  local label="${4:?setup_fake_cd requires volume label}"
  local letter="${drive,,}"
  letter="${letter%:}"
  local cd_dir="${prefix}/.cd_drive"
  [[ "$letter" != "d" ]] && cd_dir="${prefix}/.cd_drive_${letter}"

  rm -rf -- "$cd_dir"
  mkdir -p "$cd_dir" "${prefix}/dosdevices"

  local nullglob_was_set=0
  shopt -q nullglob && nullglob_was_set=1
  shopt -s nullglob
  local item
  for item in "$src_dir"/*; do
    ln -sfn -- "$item" "${cd_dir}/${item##*/}"
  done
  (( ! nullglob_was_set )) && shopt -u nullglob

  printf '%s\n' "$label" > "${cd_dir}/.windows-label"
  rm -f -- "${prefix}/dosdevices/${letter}::"
  ln -sfn -- "$cd_dir" "${prefix}/dosdevices/${letter}:"
}

_expand_reg_hive() {
  local key="$1"
  local rest="${key#\\}"
  local head="${rest%%\\*}"
  local tail=""
  if [[ "$rest" == *\\* ]]; then
    tail="\\${rest#*\\}"
  fi
  case "${head^^}" in
    HKLM|HKEY_LOCAL_MACHINE) printf 'HKEY_LOCAL_MACHINE%s\n' "$tail" ;;
    HKCU|HKEY_CURRENT_USER) printf 'HKEY_CURRENT_USER%s\n' "$tail" ;;
    HKCR|HKEY_CLASSES_ROOT) printf 'HKEY_CLASSES_ROOT%s\n' "$tail" ;;
    HKU|HKEY_USERS) printf 'HKEY_USERS%s\n' "$tail" ;;
    HKCC|HKEY_CURRENT_CONFIG) printf 'HKEY_CURRENT_CONFIG%s\n' "$tail" ;;
    *) printf '%s\n' "$key" ;;
  esac
}

_escape_reg_str() {
  local s="$1"
  s="${s//\\/\\\\}"
  s="${s//\"/\\\"}"
  printf '%s' "$s"
}

_format_reg_kv_line() {
  local name="$1" rtype="$2" data="$3"
  local lhs
  if [[ "$name" == "@" || -z "$name" ]]; then
    lhs="@"
  else
    lhs="\"$(_escape_reg_str "$name")\""
  fi

  case "${rtype^^}" in
    ""|REG_SZ|SZ)
      printf '%s="%s"\n' "$lhs" "$(_escape_reg_str "$data")"
      ;;
    REG_DWORD|DWORD)
      local val
      if [[ "$data" =~ ^0[xX][0-9A-Fa-f]+$ ]]; then
        val=$((data))
      elif [[ "$data" =~ ^[0-9]+$ ]]; then
        val=$((10#$data))
      else
        echo "Error: invalid REG_DWORD value '$data' for '$name'." >&2
        return 1
      fi
      printf '%s=dword:%08x\n' "$lhs" "$val"
      ;;
    REG_BINARY|BINARY)
      local clean="${data//[,:[:space:]]/}"
      clean="${clean,,}"
      if [[ -n "$clean" ]] && { [[ ! "$clean" =~ ^[0-9a-f]+$ ]] || (( ${#clean} % 2 != 0 )); }; then
        echo "Error: invalid REG_BINARY hex data '$data' for '$name'." >&2
        return 1
      fi
      local hex_bytes="" i
      for (( i = 0; i < ${#clean}; i += 2 )); do
        hex_bytes+="${hex_bytes:+,}${clean:i:2}"
      done
      printf '%s=hex:%s\n' "$lhs" "$hex_bytes"
      ;;
    DELETE)
      printf '%s=-\n' "$lhs"
      ;;
    *)
      echo "Error: unsupported registry value type '$rtype' for '$name'." >&2
      return 1
      ;;
  esac
}

emit_reg_file() {
  local out_file="${1:?emit_reg_file requires an output file}"
  local prefix_arch="${2:-}"
  shift 2

  local keys=()
  local vals=()
  local idx_by_key=()
  local entry raw_key name rtype data full_key kv_line wow_key subkey subkey_low

  for entry in "$@"; do
    IFS='|' read -r raw_key name rtype data <<< "$entry"
    if [[ -z "$raw_key" ]]; then
      echo "Error: malformed REG_KEYS entry '$entry' (expected KEY|NAME|TYPE|DATA)." >&2
      return 1
    fi
    full_key="$(_expand_reg_hive "$raw_key")"
    kv_line="$(_format_reg_kv_line "$name" "${rtype:-REG_SZ}" "${data:-}")" || return 1
    keys+=("$full_key")
    vals+=("$kv_line")

    if [[ "$prefix_arch" == "win64" && "${full_key,,}" == hkey_local_machine\\software\\* ]]; then
      subkey="${full_key:28}"
      subkey_low="${subkey,,}"
      if [[ -n "$subkey" && "$subkey_low" != "wine" && "$subkey_low" != wine\\* && "$subkey_low" != "wow6432node" && "$subkey_low" != wow6432node\\* && "$subkey_low" != "classes" && "$subkey_low" != classes\\* ]]; then
        wow_key="HKEY_LOCAL_MACHINE\\Software\\Wow6432Node\\${subkey}"
        keys+=("$wow_key")
        vals+=("$kv_line")
      fi
    fi
  done

  {
    printf 'Windows Registry Editor Version 5.00\r\n'
    local i last_key=""
    for (( i = 0; i < ${#keys[@]}; ++i )); do
      if [[ "${keys[i]}" != "$last_key" ]]; then
        printf '\r\n[%s]\r\n' "${keys[i]}"
        last_key="${keys[i]}"
      fi
      printf '%s\r\n' "${vals[i]}"
    done
  } > "$out_file"
}

format_cmd_preview() {
  (( $# == 0 )) && return 0
  local out="$1" arg
  shift
  for arg in "$@"; do
    out+=" ${arg}"
  done
  printf '%s\n' "$out"
}

find_catalog_patch_tool() {
  local root="${REPO_ROOT:-${GLIDE_NG_REPO:-}}"
  if [[ -n "$root" && -f "${root}/scripts/apply_catalog_patch.py" ]]; then
    printf '%s\n' "${root}/scripts/apply_catalog_patch.py"
    return 0
  fi
  local sys_prefix="${GLIDE_NG_SYS_PREFIX:-/usr}"
  if [[ -f "${sys_prefix}/share/glide-ng/scripts/apply_catalog_patch.py" ]]; then
    printf '%s\n' "${sys_prefix}/share/glide-ng/scripts/apply_catalog_patch.py"
    return 0
  fi
  return 1
}

resolve_catalog_patch_spec() {
  local spec_ref="${1:?resolve_catalog_patch_spec requires a spec path or <slug>/<name>}"
  if [[ -f "$spec_ref" ]]; then
    printf '%s\n' "$spec_ref"
    return 0
  fi
  if [[ -n "${GAME_DIR:-}" && -f "${GAME_DIR}/${spec_ref}" ]]; then
    printf '%s\n' "${GAME_DIR}/${spec_ref}"
    return 0
  fi

  local root="${REPO_ROOT:-${GLIDE_NG_REPO:-}}"
  local sys_prefix="${GLIDE_NG_SYS_PREFIX:-/usr}"
  local clean="${spec_ref%.json}"
  if [[ "$clean" == */* && "$clean" != /* ]]; then
    local slug="${clean%%/*}"
    local name="${clean#*/}"
    if [[ -n "$slug" && -n "$name" && "$name" != */* && "$slug" != "." && "$slug" != ".." && "$name" != "." && "$name" != ".." ]]; then
      local candidate
      for candidate in \
        "${root:+${root}/docs/catalog/games/${slug}/patches/${name}.json}" \
        "${sys_prefix}/share/glide-ng/catalog/games/${slug}/patches/${name}.json" \
        "${sys_prefix}/share/glide-ng/catalog/${slug}/patches/${name}.json"; do
        if [[ -n "$candidate" && -f "$candidate" ]]; then
          printf '%s\n' "$candidate"
          return 0
        fi
      done
    fi
  fi
  return 1
}

apply_binary_patch() {
  local spec_ref="${1:?apply_binary_patch requires a spec path or <slug>/<name>}"
  local target_arg="${2:-}"
  shift $(( $# >= 2 ? 2 : 1 ))

  local tool
  tool="$(find_catalog_patch_tool || true)"
  if [[ -z "$tool" ]]; then
    echo "Error: catalog patch tool not found (expected REPO_ROOT/scripts/apply_catalog_patch.py; set GLIDE_NG_REPO)." >&2
    return 1
  fi
  if ! command -v python3 >/dev/null 2>&1; then
    echo "Error: python3 is required for apply_binary_patch." >&2
    return 1
  fi

  local spec_file
  if ! spec_file="$(resolve_catalog_patch_spec "$spec_ref")"; then
    echo "Error: binary patch spec not found: ${spec_ref}" >&2
    return 1
  fi

  local base_dir=""
  if declare -F default_exec_cwd >/dev/null; then
    base_dir="$(default_exec_cwd)"
  elif [[ -n "${WINE_PREFIX:-}" && -n "${WIN_GAME_DIR:-}" ]]; then
    base_dir="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  elif [[ -n "${WINE_PREFIX:-}" ]]; then
    base_dir="${WINE_PREFIX}"
  elif [[ -n "${GAME_DIR:-}" ]]; then
    base_dir="${GAME_DIR}"
  fi

  local target_path="$target_arg"
  if [[ -z "$target_path" ]]; then
    target_path="${base_dir:-.}"
  elif [[ "$target_path" != /* && -n "$base_dir" && -d "$base_dir" ]]; then
    target_path="${base_dir}/${target_path}"
  fi

  python3 "$tool" "$@" "$spec_file" "$target_path"
}
