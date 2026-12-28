---
name: lirio-packaging
description: >-
  Rules, cache-preservation patterns, and known build pitfalls for adding or updating packages in Lírio Linux (packages/, Containerfile.in, scripts/assemble-system.sh).
  Use whenever adding a package, fixing a build error, or modifying Containerfile.in / Containerfile.
---

# Lírio Packaging & BuildKit Cache Guide

## 1. Preserving the 40-Minute Docker BuildKit Cache
- **NEVER** modify or `git checkout` an early stage (`01-core` through `10-vulkan-mesa`) unless you intentionally want to rebuild everything downstream.
- **Override pattern:** To replace or add a package without invalidating earlier stages, place the recipe at the end of `packages/11-desktop-experience/` (inside the `system-erofs` stage).
  - If replacing an existing package (e.g. `flatpak`), use a later alphabetical `PKG_NAME` (e.g. `flatpak-fixed`) because `assemble-system.sh` extracts `out/pkgs/*.tar.zst` alphabetically.
- **NEVER** run `docker run debian:trixie-slim ...` locally — it can pull/shift the base image digest and break BuildKit's cache key.
- Edit **both** `Containerfile.in` and `Containerfile` in sync when adding a late-stage step (avoid running `gen-containerfile.sh` if it rewrites timestamps/order unnecessarily, or check `git diff Containerfile` before building).

## 2. Glibc 2.40 (Lírio) vs Glibc 2.41 (Debian Trixie Host)
- **NEVER** export `LD_LIBRARY_PATH="$STAGE_DIR/usr/lib"` globally — host tools (`sh`, `python3`, `ninja`, `cmake`) are linked against Debian's glibc 2.41 and will crash on Lírio's glibc 2.40.
- To run a staged Lírio binary during build (e.g. `localedef`, `depmod`, `glib-compile-resources`, `llvm-config`), invoke it explicitly via the staged loader:
  ```sh
  "$STAGE_DIR/usr/lib/ld-linux-x86-64.so.2" --library-path "$STAGE_DIR/usr/lib" "$STAGE_DIR/usr/bin/<tool>" "$@"
  ```
- Always pass `GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext"` for Meson/Gettext packages that use ITS rules (`upower`, `accountsservice`, `flatpak`).

## 3. Known Compiler & Tool Pitfalls
- **GCC 14 strictness:** Add `-Wno-implicit-function-declaration` in `-Dc_args` for older C subprojects (e.g. `accountsservice`'s `mocklibc`).
- **Rust (`rustc 1.85.1` in Debian Trixie):** Pin crates whose latest transitive deps require newer Rust (e.g. `instability = "=0.3.7"` for `ratatui 0.29`; `oo7 0.4.3` for `ashpd 0.11`).
- **`strip` clears SUID bits:** `scripts/assemble-system.sh` runs `strip` on `$DEST/bin`, which resets `04755 -> 0755`. Any SUID binary (`sudo`, `su`, `passwd`, `fusermount3`, `pkexec`, `polkit-agent-helper-1`) MUST have `chmod 4755` restored **after** `strip`.
- **Kernel firmware drivers MUST be `=m`, not `=y`:** GPU (`amdgpu`, `nouveau`, `xe`, `i915`), Wi-Fi (`iwlwifi`, `rtw88`, `rtw89`), and BT drivers must be loadable modules so `udevd` loads them after `/System/Libraries/firmware` is mounted.
- **`linux-firmware` symlinks:** Tarballs omit physical symlinks (e.g. `nvidia/tu106/gsp -> ../tu102/gsp/`); always keep the `WHENCE` `Link:` parsing loop in `Containerfile.in`.

## 4. Standard Build Commands
```bash
# Build system.erofs, bzImage, initramfs.cpio.gz
DOCKER_BUILDKIT=1 docker build --progress=plain -f Containerfile --target export --output type=local,dest=./out .

# Build bootable UEFI Live ISO (out/lirio-live.iso)
DOCKER_BUILDKIT=1 docker build --progress=plain -f Containerfile --target export-iso --output type=local,dest=./out .
```
