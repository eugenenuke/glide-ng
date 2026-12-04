# CD-ROM mounting (CDEmu + udisksctl) and Wine dosdevices D: linking for glide-wine.

CD_MOUNT_POINT=""
CD_BLOCK_DEV=""
CD_LOADED_BY_US=0
CD_MOUNTED_BY_US=0
CDDIR=""

_parse_cdemu_device_mapping() {
  local dev_idx="${1:-0}"
  local line
  while IFS= read -r line || [[ -n "$line" ]]; do
    if [[ "$line" =~ ^[[:space:]]*([0-9]+)[[:space:]]+(/dev/[^[:space:]]+) ]]; then
      if [[ "${BASH_REMATCH[1]}" == "$dev_idx" ]]; then
        printf '%s\n' "${BASH_REMATCH[2]}"
        return 0
      fi
    fi
  done
  return 0
}

_parse_lsblk_cdemu_dev() {
  local dev_idx="${1:-0}"
  awk -v idx="$dev_idx" 'BEGIN { n = 0 } tolower($0) ~ /cdemu/ { if (n == (idx + 0)) { print $1; exit } n++ }'
}

detect_cdemu_block_dev() {
  local dev_idx="${1:-${CDEMU_DEV:-0}}"
  local dev=""

  # 1. Authoritative cdemu mapping when daemon reports SCSI CD-ROM paths.
  if command -v cdemu >/dev/null 2>&1; then
    dev="$(cdemu device-mapping 2>/dev/null | _parse_cdemu_device_mapping "$dev_idx" || true)"
    if [[ -n "$dev" && -b "$dev" ]]; then
      printf '%s\n' "$dev"
      return 0
    fi
  fi

  local nullglob_was_set=0
  shopt -q nullglob && nullglob_was_set=1
  shopt -s nullglob

  # 2. Direct vhba sysfs lookup (immune to device numbering shifts after suspend/resume).
  local blk_path
  for blk_path in /sys/devices/platform/vhba/host*/target*/*:0:"${dev_idx}":0/block/sr*; do
    if [[ -d "$blk_path" ]]; then
      dev="/dev/$(basename "$blk_path")"
      if [[ -b "$dev" ]]; then
        (( ! nullglob_was_set )) && shopt -u nullglob
        printf '%s\n' "$dev"
        return 0
      fi
    fi
  done

  # 3. Udev stable symlinks for vhba / CDEmu.
  local serial_idx="$dev_idx"
  if [[ "$dev_idx" =~ ^[0-9]+$ ]]; then
    printf -v serial_idx '%03d' "$((10#$dev_idx))"
  fi
  local udev_link resolved
  for udev_link in \
    "/dev/disk/by-path/platform-vhba-scsi-0:0:${dev_idx}:0" \
    "/dev/disk/by-id/scsi-1CDEmu_CD-ROM_${serial_idx}"; do
    if [[ -e "$udev_link" ]]; then
      resolved="$(readlink -f -- "$udev_link" 2>/dev/null || true)"
      if [[ -n "$resolved" && -b "$resolved" ]]; then
        (( ! nullglob_was_set )) && shopt -u nullglob
        printf '%s\n' "$resolved"
        return 0
      fi
    fi
  done

  # 4. lsblk including VENDOR (CDEmu sets VENDOR=CDEmu, MODEL=CD-ROM).
  if command -v lsblk >/dev/null 2>&1; then
    dev="$(lsblk -dn -o PATH,VENDOR,MODEL 2>/dev/null | _parse_lsblk_cdemu_dev "$dev_idx" || true)"
    if [[ -n "$dev" && -b "$dev" ]]; then
      (( ! nullglob_was_set )) && shopt -u nullglob
      printf '%s\n' "$dev"
      return 0
    fi
  fi

  # 5. Pure sysfs vendor scan across attached sr* drives.
  if [[ "$dev_idx" =~ ^[0-9]+$ ]]; then
    local sys_sr vendor match_idx=0 target_idx="$((10#$dev_idx))"
    for sys_sr in /sys/block/sr*; do
      [[ -r "${sys_sr}/device/vendor" ]] || continue
      vendor="$(<"${sys_sr}/device/vendor")"
      if [[ "${vendor,,}" == *cdemu* ]]; then
        if (( match_idx == target_idx )); then
          dev="/dev/$(basename "$sys_sr")"
          if [[ -b "$dev" ]]; then
            (( ! nullglob_was_set )) && shopt -u nullglob
            printf '%s\n' "$dev"
            return 0
          fi
        fi
        match_idx=$((match_idx + 1))
      fi
    done
  fi

  (( ! nullglob_was_set )) && shopt -u nullglob
  printf '/dev/sr%s\n' "$dev_idx"
}

cdemu_status_for_dev() {
  local dev_idx="${1:-0}"
  command -v cdemu >/dev/null 2>&1 || return 1
  local line dev loaded filename
  while IFS= read -r line; do
    [[ "$line" =~ ^([0-9]+)[[:space:]]+([^[:space:]]+)(.*)$ ]] || continue
    dev="${BASH_REMATCH[1]}"
    loaded="${BASH_REMATCH[2]}"
    filename="${BASH_REMATCH[3]}"
    filename="${filename#"${filename%%[![:space:]]*}"}"
    filename="${filename%"${filename##*[![:space:]]}"}"
    if [[ "$dev" == "$dev_idx" ]]; then
      if [[ "${loaded,,}" == "true" ]]; then
        printf 'LOADED|%s\n' "$filename"
      else
        printf 'UNLOADED|\n'
      fi
      return 0
    fi
  done < <(cdemu status 2>/dev/null || true)
  return 1
}

_poll_mount_target() {
  local blk="$1"
  local tries="${2:-5}"
  local target="" i
  for (( i = 0; i < tries; ++i )); do
    target="$(findmnt -nl --first-only -o TARGET "$blk" 2>/dev/null || true)"
    if [[ -n "$target" ]]; then
      printf '%s\n' "$target"
      return 0
    fi
    sleep 0.2
  done
  return 1
}

_unmount_block_dev() {
  local blk="$1"
  [[ -n "$blk" ]] || return 0
  local mnt=""
  mnt="$(findmnt -nl --first-only -o TARGET "$blk" 2>/dev/null || true)"
  [[ -n "$mnt" ]] || return 0
  if command -v udisksctl >/dev/null 2>&1; then
    udisksctl unmount -b "$blk" --no-user-interaction >/dev/null 2>&1 && return 0
  fi
  umount "$blk" >/dev/null 2>&1 || umount "$mnt" >/dev/null 2>&1 || true
}

link_prefix_cd_drive() {
  local prefix_dir="$1"
  local drive_letter="${2:-d}"
  local mount_point="$3"
  local block_dev="${4:-}"

  [[ -n "$prefix_dir" && -n "$mount_point" ]] || return 0
  if [[ ! -d "${prefix_dir}/dosdevices" && ! -d "${prefix_dir}/drive_c" ]]; then
    return 0
  fi

  mkdir -p "${prefix_dir}/dosdevices"
  local low="${drive_letter,,}"
  ln -sfn "$mount_point" "${prefix_dir}/dosdevices/${low}:"
  if [[ -n "$block_dev" ]]; then
    ln -sfn "$block_dev" "${prefix_dir}/dosdevices/${low}::"
  else
    rm -f -- "${prefix_dir}/dosdevices/${low}::"
  fi
}

_is_audio_only_cd_image() {
  local img="${1:-}"
  [[ -f "$img" ]] || return 1
  local lower="${img,,}"
  case "$lower" in
    *.cue)
      if grep -iqE '^[[:space:]]*TRACK[[:space:]]+[0-9]+[[:space:]]+AUDIO([[:space:]]|$)' "$img" && \
         ! grep -iqE '^[[:space:]]*TRACK[[:space:]]+[0-9]+[[:space:]]+(MODE[12]|CDI)' "$img"; then
        return 0
      fi
      ;;
    *.ccd)
      # Redbook Q-subchannel Control bit 2 (0x04) marks data tracks; audio-only discs have none.
      if grep -iqE '^[[:space:]]*Control=0x0?[0-3]([[:space:]]|$)' "$img" && \
         ! grep -iqE '^[[:space:]]*Control=0x0?[4-7c-fC-F]([[:space:]]|$)' "$img"; then
        return 0
      fi
      ;;
  esac
  return 1
}

mount_game_cd() {
  local cdimg="${1:-}"
  local prefix_dir="${2:-}"
  local drive_letter="${3:-d}"
  local cd_method="${4:-auto}"

  CD_MOUNT_POINT=""
  CD_BLOCK_DEV=""
  CD_LOADED_BY_US=0
  CD_MOUNTED_BY_US=0
  CDDIR=""

  [[ -z "$cdimg" || "$OPT_NO_CD" -eq 1 || "${cd_method,,}" == "none" ]] && return 0

  if [[ -d "$cdimg" ]]; then
    CD_MOUNT_POINT="$(cd -P "$cdimg" && pwd)"
    CDDIR="$CD_MOUNT_POINT"
    if (( ! OPT_DRY_RUN )); then
      link_prefix_cd_drive "$prefix_dir" "$drive_letter" "$CD_MOUNT_POINT"
    fi
    return 0
  fi

  if [[ ! -f "$cdimg" ]]; then
    if (( OPT_DRY_RUN )); then
      echo "[dry-run] Warning: CDIMG does not exist: ${cdimg}" >&2
      return 0
    fi
    echo "Error: CDIMG not found: ${cdimg}" >&2
    exit 1
  fi

  local audio_only=0
  if [[ "${cd_method,,}" == "audio" ]] || { [[ "${cd_method,,}" == "auto" ]] && _is_audio_only_cd_image "$cdimg"; }; then
    audio_only=1
  fi

  local dev_idx="${CDEMU_DEV:-0}"
  if (( OPT_DRY_RUN )); then
    if (( audio_only )); then
      echo "[dry-run] CDIMG=${cdimg} (cdemu dev ${dev_idx} -> ${drive_letter^^}:: audio-only)" >&2
    else
      echo "[dry-run] CDIMG=${cdimg} (cdemu dev ${dev_idx} -> ${drive_letter^^}:)" >&2
    fi
    return 0
  fi

  if ! command -v cdemu >/dev/null 2>&1; then
    echo "Error: 'cdemu' not found on PATH (needed to mount CDIMG '${cdimg}'; pass --no-cd to skip)." >&2
    exit 1
  fi

  local want_abs status_line st loaded_img=""
  want_abs="$(readlink -f -- "$cdimg" 2>/dev/null || echo "$cdimg")"
  status_line="$(cdemu_status_for_dev "$dev_idx" || true)"
  if [[ -n "$status_line" ]]; then
    IFS='|' read -r st loaded_img <<< "$status_line"
  else
    st="UNLOADED"
  fi

  CD_BLOCK_DEV="$(detect_cdemu_block_dev "$dev_idx")"

  local need_load=1
  local did_unload=0
  if [[ "$st" == "LOADED" && -n "$loaded_img" ]]; then
    local loaded_abs
    loaded_abs="$(readlink -f -- "$loaded_img" 2>/dev/null || echo "$loaded_img")"
    if [[ "$loaded_abs" == "$want_abs" ]]; then
      need_load=0
    else
      echo "[glide-wine] Unloading previous CDEmu image on dev ${dev_idx}: ${loaded_img}" >&2
      _unmount_block_dev "$CD_BLOCK_DEV"
      cdemu unload "$dev_idx" >/dev/null
      did_unload=1
    fi
  elif [[ "$st" == "LOADED" ]]; then
    _unmount_block_dev "$CD_BLOCK_DEV"
    cdemu unload "$dev_idx" >/dev/null
    did_unload=1
  fi

  if (( did_unload )); then
    # Wait briefly for cdemud to finish tearing down the previous medium before
    # loading a new image (avoids GDBus AlreadyLoaded race).
    local wait_i cur_line cur_st
    for wait_i in 1 2 3 4 5 6 7 8 9 10; do
      cur_line="$(cdemu_status_for_dev "$dev_idx" || true)"
      cur_st="${cur_line%%|*}"
      [[ "$cur_st" != "LOADED" ]] && break
      sleep 0.1
    done
  fi

  if (( need_load )); then
    echo "[glide-wine] Loading CD image via CDEmu dev ${dev_idx}: ${cdimg}" >&2
    cdemu load "$dev_idx" "$cdimg" >/dev/null
    CD_LOADED_BY_US=1
    CD_BLOCK_DEV="$(detect_cdemu_block_dev "$dev_idx")"
  fi

  if [[ ! -b "$CD_BLOCK_DEV" ]]; then
    echo "Error: loaded '${cdimg}' on CDEmu dev ${dev_idx}, but block device '${CD_BLOCK_DEV}' does not exist." >&2
    exit 1
  fi

  if (( need_load )) && command -v udevadm >/dev/null 2>&1; then
    udevadm settle --timeout=3 >/dev/null 2>&1 || true
  fi

  if (( audio_only )); then
    # Pure Redbook Audio CDs have no ISO-9660 filesystem to mount via udisksctl.
    # Wine mcicda.dll reads digital audio directly from dosdevices/<drive>:: -> /dev/srN
    # as long as dosdevices/<drive>: points to an existing directory marked cdrom.
    local audio_stub="${prefix_dir}/.cd_audio_${drive_letter,,}"
    mkdir -p "$audio_stub"
    CD_MOUNT_POINT="$audio_stub"
    CDDIR="$CD_MOUNT_POINT"
    link_prefix_cd_drive "$prefix_dir" "$drive_letter" "$CD_MOUNT_POINT" "$CD_BLOCK_DEV"
    echo "[glide-wine] Audio-only CD loaded on ${CD_BLOCK_DEV} (${drive_letter^^}:: -> ${CD_BLOCK_DEV}, skipping filesystem mount)." >&2
    return 0
  fi

  CD_MOUNT_POINT="$(_poll_mount_target "$CD_BLOCK_DEV" 2 || true)"
  local mount_err=""
  if [[ -z "$CD_MOUNT_POINT" ]] && command -v udisksctl >/dev/null 2>&1; then
    local attempt=0 busy_hits=0
    for (( attempt = 0; attempt < 15; ++attempt )); do
      CD_MOUNT_POINT="$(findmnt -nl --first-only -o TARGET "$CD_BLOCK_DEV" 2>/dev/null || true)"
      [[ -n "$CD_MOUNT_POINT" ]] && break
      if mount_err="$(udisksctl mount -b "$CD_BLOCK_DEV" --no-user-interaction 2>&1)"; then
        CD_MOUNTED_BY_US=1
        CD_MOUNT_POINT="$(_poll_mount_target "$CD_BLOCK_DEV" 10 || true)"
        break
      fi
      if [[ "${mount_err,,}" == *"already mounted"* ]]; then
        CD_MOUNT_POINT="$(_poll_mount_target "$CD_BLOCK_DEV" 2 || true)"
        [[ -n "$CD_MOUNT_POINT" ]] && break
        busy_hits=$((busy_hits + 1))
        (( busy_hits >= 2 )) && break
      fi
      sleep 0.3
    done
  fi

  if [[ -z "$CD_MOUNT_POINT" ]]; then
    echo "Error: loaded '${cdimg}' on ${CD_BLOCK_DEV}, but failed to mount it automatically." >&2
    if [[ -n "$mount_err" ]]; then
      echo "  udisksctl: ${mount_err}" >&2
    fi
    if [[ "${mount_err,,}" == *"busy"* || "${mount_err,,}" == *"already mounted"* ]] && command -v fuser >/dev/null 2>&1; then
      local holders=""
      if holders="$(fuser -mv "$CD_BLOCK_DEV" 2>&1)"; then
        echo "  Hint: process(es) still holding ${CD_BLOCK_DEV} (e.g. a shell cd'd into an unmounted CD):" >&2
        printf '%s\n' "$holders" | sed 's/^/    /' >&2
      fi
    fi
    exit 1
  fi

  CDDIR="$CD_MOUNT_POINT"
  link_prefix_cd_drive "$prefix_dir" "$drive_letter" "$CD_MOUNT_POINT" "$CD_BLOCK_DEV"
}

unmount_game_cd() {
  if (( CD_MOUNTED_BY_US || CD_LOADED_BY_US )); then
    _unmount_block_dev "$CD_BLOCK_DEV"
  fi
  if (( CD_LOADED_BY_US )) && command -v cdemu >/dev/null 2>&1; then
    cdemu unload "${CDEMU_DEV:-0}" >/dev/null 2>&1 || true
  fi
  CD_MOUNTED_BY_US=0
  CD_LOADED_BY_US=0
}
