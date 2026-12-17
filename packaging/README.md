# Linux Packaging for `glide-ng`

`glide-ng` uses component-tagged CMake `install()` rules (`GNUInstallDirs`) to stage clean FHS trees for split Linux packages across Debian/Ubuntu (`.deb`), Fedora/RHEL (`.rpm`), and Arch Linux (`.pkg.tar.zst`).

## Split Package Layout

| Package | Arch | CMake Component(s) | Installed Contents |
| :--- | :--- | :--- | :--- |
| `glide-ng-libs` | `x86_64` / `amd64` | `libs` | `libglide.so*`, `libglide2x.so*`, `libglide3x.so*` (incl. unversioned `.so` symlinks for DOSBox `dlopen`), `glide-ng.ini.example`, `LICENSE`, `THIRD_PARTY_NOTICES.md` |
| `glide-ng-tools` | `x86_64` / `amd64` | `tools`, `demos` | `/usr/bin/glide{2,3}_{info,bench,envtest,conformance,cube,gears}`, `/usr/bin/glide211_conformance`, `/usr/libexec/glide-ng/demos/*` |
| `glide-ng-dos` | `all` / `noarch` / `any` | `dos` | `/usr/share/glide-ng/dos/GLIDE2X.OVL`, `/usr/share/glide-ng/dos/tools/*.exe` |
| `glide-ng-win32` | `all` / `noarch` / `any` | `win32` | `/usr/share/glide-ng/win32/{glide,glide2x,glide3x}.dll`, `/usr/share/glide-ng/win32/tools/*.exe` |
| `glide-ng-launchers` | `all` / `noarch` / `any` | `launchers` | `glide-dosbox` & `glide-wine` under `/usr/share/glide-ng/launchers/` + `/usr/bin/` symlinks, catalog presets, helper scripts, Bash completions |
| `glide-ng` | `x86_64` / `amd64` | *(meta-package)* | Depends on `glide-ng-libs`, `glide-ng-tools`, `glide-ng-launchers`; recommends `glide-ng-dos`, `glide-ng-win32` |

---

## Building `.deb` and `.rpm` Locally (`nfpm`)

1. Install [`nfpm`](https://nfpm.goreleaser.com/install/) (single Go binary, no `dpkg-buildpackage` or `rpmbuild` required).
2. Configure and build a Release tree:
   ```bash
   cmake -S . -B build_release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
   cmake --build build_release -j"$(nproc)"
   ```
3. Build `.deb` and/or `.rpm` packages:
   ```bash
   # Both .deb and .rpm (reads version from root VERSION)
   ./packaging/build_packages.sh --build-dir build_release --out-dir dist/packages

   # Debian/Ubuntu only with distro tag
   ./packaging/build_packages.sh --build-dir build_release --format deb --distro ubuntu24.04 --out-dir dist/packages

   # Fedora/RHEL only
   ./packaging/build_packages.sh --build-dir build_release --format rpm --distro fedora41 --out-dir dist/packages
   ```
   Optional components (`dos`, `win32`) are skipped automatically if Open Watcom / MinGW-w64 cross-builds were not built in `--build-dir`.

---

## Building Arch Linux Packages Locally (`makepkg`)

### Source split package (`packaging/arch/PKGBUILD`)
Builds `glide-ng-libs`, `glide-ng-tools`, `glide-ng-launchers`, and `glide-ng` from the tagged GitHub source archive:

```bash
cd packaging/arch
updpkgsums
makepkg -s --clean
```

### Binary split package (`packaging/arch/glide-ng-bin/PKGBUILD`)
Repackages official GitHub Release archives into all 6 split packages (`glide-ng-bin`, `glide-ng-libs-bin`, `glide-ng-tools-bin`, `glide-ng-dos`, `glide-ng-win32`, `glide-ng-launchers-bin`) with `provides`/`conflicts` against the source packages so both `glide-ng` and `glide-ng-bin` can coexist in AUR, and zero compiler or cross-compiler `makedepends`:

```bash
cd packaging/arch/glide-ng-bin
updpkgsums
makepkg -s --clean
```

---

## Publishing to AUR

For either `glide-ng` (from `packaging/arch/`) or `glide-ng-bin` (from `packaging/arch/glide-ng-bin/`):

1. Update `pkgver` (and reset `pkgrel=1`) in `PKGBUILD` to match the published `v<X.Y.Z>` GitHub Release tag.
2. Refresh checksums and generate `.SRCINFO` (requires `pacman-contrib` for `updpkgsums`):
   ```bash
   updpkgsums
   makepkg --printsrcinfo > .SRCINFO
   ```
3. Verify the build cleanly in a fresh directory (`makepkg -sf`) and inspect package contents (`tar -tvf *.pkg.tar.zst`).
4. Copy `PKGBUILD` and `.SRCINFO` into your cloned AUR repository (`ssh://aur@aur.archlinux.org/glide-ng.git` or `glide-ng-bin.git`), commit, and push:
   ```bash
   git add PKGBUILD .SRCINFO
   git commit -m "Update to v<X.Y.Z>"
   git push
   ```
