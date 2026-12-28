---
name: lirio-architecture
description: >-
  Architectural map and permanent design constraints of Lírio Linux (immutable EROFS layout, lirio-hide, UsrMerge symlinks, A/B/C slots, Live ISO, user preferences).
  Use when designing system services, initramfs changes, installer logic, Flatpak/bwrap integrations, or desktop defaults.
---

# Lírio Linux Architecture & Constraints

## 1. Filesystem Hierarchy
- **`/System`** (read-only EROFS, slot `SYSTEM_A`/`SYSTEM_B`/`SYSTEM_C`):
  - Real dirs: `/System/Binaries`, `/System/Libraries`, `/System/Resources`, `/System/Defaults/Config`.
  - Relative POSIX symlinks inside `/System`: `bin -> Binaries`, `sbin -> Binaries`, `lib -> Libraries`, `lib64 -> Libraries`, `libexec -> Libraries`, `share -> Resources`.
- **Root (`/`, tmpfs created by `initramfs/init`):**
  - Visible Lírio dirs: `System`, `Config` (OverlayFS), `Apps`, `AppData`, `Users`, `Data`, `Temp`.
  - Hidden POSIX UsrMerge symlinks (MANDATORY for Flatpak/`bwrap`!):
    - `/usr -> System`
    - `/bin -> usr/bin`, `/sbin -> usr/sbin`, `/lib -> usr/lib`, `/lib64 -> usr/lib64`
    - `/etc -> Config`, `/var -> Data`, `/tmp -> Temp`
- **Persistent disk layout (GPT UEFI):**
  - `p1` `512 MiB` FAT32 `EFI` (`systemd-boot`, `vmlinuz-a`, `initramfs-a.img`, fallback `/EFI/BOOT/BOOTX64.EFI` + `startup.nsh`)
  - `p2` `2 GiB` `SYSTEM_A` (active EROFS), `p3` `2 GiB` `SYSTEM_B`, `p4` `2 GiB` `SYSTEM_C`
  - `p5` Rest of disk Btrfs `PERSIST` with subvolumes: `@config`, `@apps`, `@users`, `@data`, `@docker`, `@appdata`.

## 2. `lirio-hide` Kernel Patch (`kernel/apply-lirio-hide.pl`)
- Intercepts `getdents64()` ONLY (not `stat`/`fstatat`/`open`) to hide POSIX compat entries in `/`, `/System`, and `/Users/<user>` (`.config`, `.local`, `.cache`).
- **Critical pitfall:** Any program that enumerates `/` via `readdir("/")` (like Flatpak's `common/flatpak-run-dbus.c` `add_bwrap_wrapper`) will NOT see `/usr`, `/lib64`, `/bin`, `/run`, `/etc`, `/var`, `/tmp`, `/proc`, `/sys`, `/dev`. Patch such tools to probe those entries via `fstatat(..., AT_SYMLINK_NOFOLLOW)`.

## 3. Live ISO Mode (`lirio.live=1`)
- Boots in `en_US.UTF-8` with `us` keyboard (`rootfs/defaults/{locale.conf,vconsole.conf,environment}`).
- Autologins `guest` straight into Cutefish desktop via `/newroot/Config/cutefish-dm.conf` (`[Autologin]\nUser=guest`) written ONLY in `LIVE_MODE=1` inside `initramfs/init`.
- Moves the Live ISO mountpoint to `/Data/.lirio-live` (works on direct USB/CD and Ventoy) and creates `/Data/.lirio-live-mode` (used by `TryExec=` to hide `Instalar o Lírio Linux` on installed systems).

## 4. Permanent User Preferences & Conventions
- **Communication:** Reply to the user in concise Portuguese; write git commits and `README.md` in English.
- **Branding:** `Lírio` (with accent) in `os-release` and UI; ASCII `Lirio` in `systemd-boot` `title` entries (UEFI VGA font renders `í` as `?`).
- **FUSE3 only:** Do NOT add legacy `fuse2` (user declined due to SUID security concerns).
- **Sysctl:** `rootfs/defaults/sysctl.d/99-cachyos-settings.conf` keeps `vm.watermark_scale_factor = 125` as the default, and `lirio-mem-tuning.service` dynamically scales it down (`[10, 125]`) on high-RAM machines (>8 GiB) to maintain ~200 MiB headroom without inflating `MemTotal - MemAvailable`.
- **Encryption:** Per-user encrypted home directories are deferred until we fork/customize `cutefish-dm`.
- **Desktop stack:** `accountsservice` (`accounts-daemon.service`) is required for `cutefish-settings` Users tab; `lirio-user-avatars.service` assigns random avatars from `/System/Resources/cutefish/avatars/`.
