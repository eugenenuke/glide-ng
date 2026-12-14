# S.C.A.R.S. (1998, Vivid Image / Ubi Soft)
# Retail CloneCD (SCARS.ccd/.img/.sub) + official 1999-07-15 3dfx Glide patch (SCARS_FX_patch.rar)
# Uses Glide 2.x (ScarsFX.exe -> glide2x.dll, 640x480 / 800x600 on Voodoo2) + Redbook CD-Audio.

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/S.C.A.R.S."
WIN_GAME_DIR="Games/SCARS"

CDIMG="${GAME_MEDIA_DIR}/SCARS.ccd"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

DEFAULT_GAMESCOPE=""

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\Scars.exe||REG_SZ|C:\Games\SCARS\ScarsFX.exe'
  'HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\Scars.exe|Path|REG_SZ|C:\Games\SCARS'
)

INST_CMD=()
RUN_CMD=("ScarsFX.exe")

# Native Direct3D comparison variant (--variant=d3d; uses d7vk if available, else WineD3D)
RUN_CMD_d3d=("SCARSD3D.EXE")
RUN_WRAPPER_d3d="native"
RUN_D3D_d3d="d7vk"

post_install() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/SCARS.img"
  local fx_rar="${PATCH_DIR}/SCARS_FX_patch.rar"
  local stage="${WINE_PREFIX}/.scars_stage"

  rm -rf -- "$stage" "$root"
  mkdir -p "$root" "$stage"

  echo "[glide-wine] Extracting S.C.A.R.S. payload from SCARS.img (ISO9660 2352-byte sectors)..." >&2
  python3 - "$img" "$root" <<'PYEOF'
import os, struct, sys

img_path, out_root = sys.argv[1], sys.argv[2]
with open(img_path, "rb") as f:
    def read_sec(lba):
        f.seek(lba * 2352 + 16)
        return f.read(2048)

    pvd = read_sec(16)
    if pvd[1:6] != b"CD001":
        raise RuntimeError(f"Not a valid Mode-1 2352-byte ISO9660 image: {img_path}")
    root_lba = struct.unpack_from("<I", pvd, 156 + 2)[0]
    root_sz = struct.unpack_from("<I", pvd, 156 + 10)[0]

    def iter_dir(lba, sz):
        data = b"".join(read_sec(lba + i) for i in range((sz + 2047) // 2048))
        off = 0
        while off < sz:
            rl = data[off]
            if rl == 0:
                off = ((off // 2048) + 1) * 2048
                continue
            elba = struct.unpack_from("<I", data, off + 2)[0]
            esz = struct.unpack_from("<I", data, off + 10)[0]
            flags = data[off + 25]
            nlen = data[off + 32]
            name = data[off + 33 : off + 33 + nlen].decode("latin1").split(";")[0]
            if name not in ("\x00", "\x01"):
                yield name, elba, esz, bool(flags & 2)
            off += rl

    def extract_tree(lba, sz, dest):
        os.makedirs(dest, exist_ok=True)
        for name, elba, esz, is_dir in iter_dir(lba, sz):
            target = os.path.join(dest, name)
            if is_dir:
                extract_tree(elba, esz, target)
            else:
                with open(target, "wb") as out:
                    rem = esz
                    cur = elba
                    while rem > 0:
                        chunk = read_sec(cur)
                        out.write(chunk[:rem] if rem < 2048 else chunk)
                        rem -= 2048
                        cur += 1

    scars_entry = None
    for name, elba, esz, is_dir in iter_dir(root_lba, root_sz):
        if is_dir and name.upper() == "SCARS":
            scars_entry = (elba, esz)
            break
    if not scars_entry:
        raise RuntimeError("SCARS/ directory not found on CD image")
    extract_tree(scars_entry[0], scars_entry[1], out_root)
PYEOF

  if [[ -f "$fx_rar" ]]; then
    echo "[glide-wine] Applying S.C.A.R.S. 3dfx Glide patch (SCARS_FX_patch.rar)..." >&2
    extract_patch "$fx_rar" "$stage"
    if [[ -f "${stage}/ScarsFX.exe" ]]; then
      rm -f "${root}/SCARSFX.EXE" "${root}/ScarsFX.exe"
      cp -f "${stage}/ScarsFX.exe" "${root}/ScarsFX.exe"
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$root"
  strip_glide_dlls "$root"
}
