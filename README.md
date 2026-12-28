<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="lirio-linux-branding-pack/svg/lirio-logo-horizontal-dark.svg?v=2">
    <img alt="Lírio Linux" src="lirio-linux-branding-pack/svg/lirio-logo-horizontal-light.svg?v=2" width="420" style="max-width:100%;height:auto">
  </picture>
</p>

# Lírio Linux

An experimental immutable Linux distribution focused on a clean, predictable directory layout.

### Concept
* **Immutable base:** Read-only **EROFS** system partition (`/System`) with a **3-slot A/B/C** layout (current, previous, and older fallback) for atomic updates.
* **Clean root at the Kernel level:** Custom patch (`lirio-hide`) in `fs/readdir.c` that hides legacy FHS directories (`/usr`, `/etc`, `/var`, `/proc`, etc.) from directory listings while keeping 100% compatibility through invisible symlinks.
* **Data isolation:** Dedicated **Btrfs** subvolumes for configuration (`/Config`), applications (`/Apps`), personal files (`/Users`), and app data (`/AppData`).

> **Disclaimer:** This is a personal, experimental project built for learning and testing purposes. It is not a serious distribution and is not intended for daily driving or production use.

### Roadmap / TODO

#### Done (v0.2.0)
- [x] Independent LFS-style base (`glibc`, `systemd`, `fish`, `bash`, coreutils, PAM, Polkit, nftables, ZRAM)
- [x] Read-only `/System` EROFS image (`Binaries`, `Libraries`, `Resources`, `Defaults`) with `lirio-hide` kernel patch
- [x] Networking & Audio (`NetworkManager`, `iwd`, `systemd-resolved`, `PipeWire`, `WirePlumber`)
- [x] Graphics stack (`Wayland 1.26.0`, `wayland-protocols 1.49`, `Mesa 26.3.1` with `virgl` / `softpipe`)
- [x] Full Cutefish Desktop suite (`cutefish-dm`, `compositor`, `core`, `settings`, `terminal`, `filemanager`, `calendar`, `text-editor`, `calculator`, `clock`, `system-monitor`, `preview`, icons, wallpapers)
- [x] Flatpak + Flathub pre-configured in `/Apps/flatpak` + `xdg-desktop-portal` & `xdg-desktop-portal-cutefish`
- [x] Complete font pack (`Inter`, `Noto Mono`, `Noto Core`, `Noto Color Emoji`, `DejaVu`, `Liberation`) and cursor theme

#### Atomic A/B/C Updates & Recovery
- [x] `lirio-update` tool with 3-slot A/B/C ring (`SYSTEM_A`, `SYSTEM_B`, `SYSTEM_C` — keeps current, previous, and older fallback)
- [x] SHA-256 verification before switching slots (`manifest.env` + `scripts/mkrelease.sh`)
- [x] `systemd-boot` A/B/C boot entries with boot-counting (`+3`) and automatic boot confirmation (`lirio-boot-confirm.service`) + `lirio-update rollback [a|b|c]`
- [x] GitHub Actions CI/CD release pipeline (`.github/workflows/release.yml`) with GHCR BuildKit cache publishing `manifest.env`, `system.erofs`, `bzImage`, and `initramfs.cpio.gz` to GitHub Releases
- [ ] Cryptographic signature verification (Ed25519 / minisign) on release manifests
- [ ] Factory reset (`/Config` OverlayFS upperdir wipe) and Btrfs snapshot/rollback support for `/Users` and `/AppData`

#### Real Hardware & Graphics (v0.3.0 — verified on physical NVIDIA GTX 1650 TU106)
- [x] `LLVM 19.1.7`, `elfutils`, `libdrm 2.4.134`, `Vulkan-Headers`, and `Vulkan-Loader` (`libvulkan.so.1`)
- [x] Full `Mesa 26.3.1` drivers: Vulkan (**NVK** `nouveau`, **RADV** `amd`, **ANV** `intel`, `virtio`, `swrast`/Lavapipe) + Gallium (`radeonsi`, `iris`, `nouveau`, `zink`, `virgl`, `llvmpipe`) + video codecs
- [x] Bundled `linux-firmware 20261124` (NVIDIA GSP RM 570.144, AMD, Intel Xe/i915, Wi-Fi, Bluetooth, Ethernet) with full `WHENCE` symlinks
- [x] Physical hardware kernel drivers (NVMe, SATA AHCI, USB/UAS, SD/MMC, exFAT, AMD/NVIDIA Nouveau+GSP/Intel Xe+i915 modules, Intel/Realtek RTW88+RTW89/MediaTek/Qualcomm Wi-Fi, Bluetooth, Ethernet, UVC webcams, ACPI battery/backlight, HID multitouch)
- [x] Early CPU microcode (`intel-ucode 20261110` + `amd-ucode 20261124`) prepended to `initramfs` & VA-API (`libva`)
- [ ] Optional NVIDIA open kernel modules (`nvidia-open`) support

#### Everyday Desktop Services & Experience (v0.4.0 – v0.4.2)
- [x] `exfatprogs`, `dosfstools`, `libgudev`, `upower 1.90.9`, `power-profiles-daemon 0.30`, and `bluez 5.79`
- [x] `udisks2 2.10.1` + `libblockdev 3.2.1` + `cryptsetup 2.7.5` + `libnvme 1.11.1` + `libatasmart` + boot-time data partition auto-mount (`lirio-automount.service`) + 1-click Polkit udisks2 rule
- [x] End-to-end Flatpak `1.16.0` + Flathub support (verified running Zen Browser): dedicated `flatpak` system user, FUSE3-only SUID `fusermount3`, UsrMerge root symlinks, and `lirio-hide`-aware `xdg-dbus-proxy` `bwrap` wrapper
- [x] PipeWire `1.2.7` Bluetooth audio (`libspa-bluez5`, SBC / FastStream / HSP / HFP)
- [x] `XWayland 24.1.6` (`glamor`, `dri3`, `libepoxy`, `libxcvt`, `xkbcomp`) for legacy X11 apps and games (Steam, Wine/Proton, Electron)
- [x] Secret Service keyring (`libsecret 0.21.6` + `oo7-daemon 0.4.3` implementing `org.freedesktop.secrets`)
- [x] Default stateful `nftables` desktop firewall profile (`nftables.service`: allow established/related & ICMP, drop unsolicited inbound)
- [x] Keyboard layout & input defaults (`vconsole.conf` `br-abnt2`, `XKB_DEFAULT_LAYOUT=br`, `pt_BR.UTF-8`)
- [x] `shared-mime-info 2.4`, `desktop-file-utils 0.28`, and default Cutefish MIME associations (`mimeapps.list`)
- [x] Real-time USB/disk copy progress tuning (`vm.dirty_bytes=32M`, `vm.dirty_background_bytes=16M`, USB BDI `strict_limit=1` udev rule)
- [ ] Printing & scanning support (`cups`, `sane`, optional)
- [ ] Network shares & phone mounting (`cutefish-mountd` with SFTP/MTP/SMB, optional)

#### Installer, Out-of-Box & Polish (v0.5.0)
- [x] Bootable UEFI Live ISO (`out/lirio-live.iso` via `just build-iso`, Ventoy-ready, `en_US` Live autologin straight to desktop, RAM OverlayFS)
- [x] Clickable 22-language Rust TUI disk installer (`lirio-install` with mouse + keyboard support, searchable Cutefish languages/timezones/keymaps, GPT layout `EFI`/`SYSTEM_A`/`B`/`C`/`PERSIST` Btrfs, user/password/hostname setup, removing default `guest`)
- [x] Pre-installed **Zen Browser** + Freedesktop Platform runtime from Flathub (`flatpak-seed.erofs` mounted via OverlayFS in Live mode and copied to `@apps/flatpak` on install)
- [x] `accountsservice 23.13.9` (`accounts-daemon.service`) for `cutefish-settings` Users tab + automatic random Cutefish user avatars + `fastfetch` system & Flatpak package counts
- [x] Refresh remaining base packages (`systemd`, `PipeWire`, `WirePlumber`, `GLib`, `Mesa`, `BlueZ`, `XWayland`, `Flatpak`, etc.) to latest upstream stable releases
- [x] Graphical Flatpak store (`lirio-appstore`, built against the image's Cutefish toolkit): Flathub catalogue, per-user install/update/uninstall/launch, icons and an updates page
- [x] Flatpak apps follow the installer language (`xa.languages`, 20 locales pre-seeded) and the desktop's window-button layout (`lirio-user-defaults.service` + `skel` GTK settings, read-only GTK override for Flatpak)
- [x] Splash screen (`plymouth`) for seamless boot-to-login transition

#### Store, Updates, Theme Sync & Build Optimization (v0.6.0 – v0.6.3)
- [x] **Lírio AppStore (`lirio-appstore`) overhaul:** OS-locale AppStream metadata (`xml:lang`), real-time PTY install/update/uninstall progress bars with current component status in Operations, Cancel button across all views, Uninstall action (DetailView & Installed rows), Update All button, category-scoped & type-to-search UX, predictive icon prefetch + memory path cache, and integrated `lirio-update` A/B/C system updates (with download size and Reboot button)
- [x] **Atomic updater (`lirio-update`) polish:** `SIGTERM`/`SIGINT` cleanup traps, Live ISO guard, semver comparison (`sort -V`), pre-download free-space checks (`/Data` & `EFI`), live download progress, atomic `systemd-boot` writes, `/run/lirio-update-pending` reboot state, and working Polkit auth (`org.lirio.update.policy`, `system-auth` PAM, `wheel` admin rule, `/etc/shells`, locked `root` on install)
- [x] **Cutefish ↔ GTK/Qt theme sync (`lirio-theme-sync.service`):** watches `cutefish/services.conf` (`DarkMode`, `AccentColor`, `ColoredWindowControls`, `Font`) and syncs `gtk-3.0/gtk.css`, `gtk-4.0/gtk.css`, `settings.ini`, `glib-2.0/settings/keyfile`, `kdeglobals`, and `qt5ct`/`qt6ct` palettes for native and Flatpak apps
- [x] **EROFS Zstd compression & Containerfile optimization:** `CONFIG_EROFS_FS_ZIP_ZSTD=y` + multithreaded `mkfs.erofs -zzstd,6` shrinking `system.erofs` to ~809 MB and Live ISO (with all 20 Flatpak locales) to ~1.7 GB (under GitHub Releases' 2 GiB limit); unified `pkg-builder`, persistent `apt` cache, 10G compressed `ccache`, parallel `stage-firmware`/`stage-assets`/`stage-lirio-install`, and 2-layer `flatpak-seed`
- [x] **Security & runtime hardening:** isolated `/Temp` `tmpfs` (`mode=1777,nosuid,nodev,size=25%`) and 64 MB installed root `/`, Live-only `guest` sudoers, symlink-safe privilege-dropped user defaults/avatars, hardened `lirio-automount`/`nftables`/`polkit`, auto-generated systemd user units for D-Bus session services (`org.cutefish.FileOperations`, etc.), and modularized/hardened `lirio-install`
- [x] **Kernel & hardware expansion (v0.6.3):** BORE `7.0.2` scheduler (`sysctl kernel.sched_bore=1/0` toggle with EEVDF), `sched_ext` (`CONFIG_SCHED_CLASS_EXT=y` + BTF), Intel SOF audio (`CONFIG_SND_SOC_SOF_*` + `sof-bin v2026.09.2`), and Mesa Intel `crocus` + `intel_hasvk` for Gen7–Gen8 GPUs (Bay Trail / Ivy Bridge / Haswell)

#### Daily Driver & Containers (v0.7.0 – v0.7.2)
- [x] **Docker Engine `29.10.2` + Buildx `v0.39.1` + Distrobox `1.8.2.6`:** official static Docker Engine (`docker`, `dockerd`, `containerd`, `runc`, `docker-init`, `docker-proxy`) with socket activation (`docker.socket`), native `nftables` firewall backend (`CONFIG_NFT_NAT`/`CONFIG_NFT_MASQ`/`CONFIG_NFT_FIB*`/`CONFIG_NFT_COUNTER`/`CONFIG_NFT_REDIR`), `net.ipv4.ip_forward = 1` enabled by default (`99-lirio-network.conf`), dedicated Btrfs `@docker` subvolume (`/Data/docker`), `docker` and `systemd-journal` groups auto-assigned in `lirio-install`, and pre-configured `distrobox` (`container_manager="docker"`)
- [x] **Hybrid EROFS & desktop polish (v0.7.1 – v0.7.2):** hybrid EROFS compression (`system.erofs` with `zstd,12 -C 65536` ~882 MiB, ISO-only `flatpak-seed.erofs` with `lzma,6 -C 65536`, bringing the Live ISO down to ~1.56 GiB), `XKBLAYOUT` written to `/etc/default/keyboard` & `/etc/vconsole.conf` for `cutefish-compositor`, Cutefish Settings storage check patched from `/` (`tmpfs`) to `/Users` (Btrfs `PERSIST`), and `stage-kernel` DWARF cleanup for leaner CI layers

#### NVIDIA Open, Cutefish Polish & Hardware Tuning (v0.8.0 – v0.8.3)
- [x] **NVIDIA Open `620.85.02` + GLVND + basic host CUDA:** `open-gpu-kernel-modules` built against Linux 7.3.7, `libglvnd` `1.7.0` + `libXext` `1.3.6` + Mesa `-Dglvnd=enabled`, full `firmware/` (GSP/ucodes for Turing, Ampere, Ada, Blackwell), lean userspace GL/EGL/Vulkan/Wayland/GBM + NVENC/NVDEC + basic host CUDA (`libcuda`, `libnvidia-ptxjitcompiler`, `libnvidia-ml` for Docker/Distrobox), `nvidia-suspend`/`resume`/`hibernate` units, and quiet console `kernel.printk = 3 4 1 3`
- [x] **Slot-aware Flatpak NVIDIA runtime (`lirio-nvidia-flatpak`):** pre-downloads and `flatpak pin`s `org.freedesktop.Platform.GL.nvidia-<ver>` (plus `GL32` when i386/Steam is present) per A/B/C slot during `lirio-update apply` (and on first boot via `lirio-nvidia-flatpak.service`), keeping rollbacks GPU-accelerated even offline and pruning runtimes only when a slot is overwritten
- [x] **Hardware, Boot & Service Polish (v0.8.2 – v0.8.3):** `usb-modeswitch 2.6.2` + `usb-modeswitch-data 20251207` + `jimtcl 0.83` for Realtek USB Wi-Fi dongles (`0bda:1a2b` → `0bda:c812`), `CONFIG_CPU_FREQ_DEFAULT_GOV_SCHEDUTIL=y` (fixes CPU locked at min clock), KVM (`CONFIG_KVM`/`KVM_INTEL`/`KVM_AMD`/`VHOST_*`), `i2c-dev` (DDC/CI), `pkcs8_key_parser`, `CONFIG_CFG80211=m` + `CONFIG_MAC80211=m` (`regulatory.db`), pinned BORE `7.0.4`, dynamic `lirio-mem-tuning` (`vm.watermark_scale_factor` scaled by RAM), lock-screen PAM (`cutefish-auth` + SUID `unix_chkpwd`), Plymouth `24.004.60` `lirio` splash theme (with clean `cutefish-dm` handoff), Cutefish `disk-utility` + `video-player` (`libmpv 0.40.0` + `libplacebo` + `libass`), `git 2.47.3` + `gh 2.108.0`, redesigned `lirio-appstore` matching Cutefish Settings/File Explorer (accent-tinted active sidebar label & minimalist shopping bag icon), and hardened boot services (`lirio-update`, `lirio-user-avatars`, `lirio-boot-confirm`, `lirio-automount`, `lirio-theme-sync`, `nftables`, PipeWire RT limits, Btrfs `noatime` + HDD/SSD `read_ahead_kb`)

#### AppImage Drag-to-Install, Full i18n, System Polish & Upstream Refresh (v0.9.0)
- [x] **macOS-style Drag-to-Install & AppImage Manager in `lirio-appstore`:** drop-to-install modal for `.AppImage`, `.flatpak`, `.flatpakref`, and `.flatpakrepo` files using native Cutefish folder icons, storing AppImages in `/Apps/appimage` with automatic **FUSE2 → FUSE3** runtime conversion (`AppImage/type2-runtime`), automatic `.desktop` + icon extraction (with instant Launchpad symlink), and **Gear Lever-style** update checking/downloading (`.upd_info`, GitHub, GitLab, Codeberg, static URLs)
- [x] **Full `lirio-appstore` i18n & visual polish:** localized across all 20 Cutefish languages + US English (`en_US`), matched exact File Manager dark/light surface palette, dark-blue outlined shopping bag icon, and refined card button alignment
- [x] **System Monitor, Memory, Gaming & Boot Polish:** per-core & average CPU clock speed (GHz) in `cutefish-system-monitor`, `htop`/`free`-accurate real RAM usage reporting in both `fastfetch` (`lirio-mem-usage`) and `cutefish-system-monitor`, working Cutefish power profiles (`power-profiles-daemon.policy` + `51-lirio-power-profiles.rules`), `libglvnd` + `XWayland` GLX enabled (verified running Steam Flatpak + games on NVIDIA), `xdg-open`/`xdg-mime`/`xdg-settings` wrappers + default browser/AppImage/Flatpak file associations (including `cutefish-filemanager` `.AppImage` handoff to `lirio-appstore`), `CONFIG_SYSFB_SIMPLEFB=y` early `simpledrm` framebuffer + `loglevel=3` + smooth Plymouth splash handoff, persistent `/etc/lirio/kernel-args` + non-root `lirio-update status`, `clock` group for `systemd 263` udev, and native `just 1.60.0`
- [x] **Full upstream refresh & RAM `tmpfs` build pipeline:** pinned `debian:trixie-slim@sha256`, all 19 Cutefish repositories, `fastfetch 2.73.1`, and `nerd-fonts 3.5.1`; updated `systemd 263`, `glib 2.90.3`, `pipewire 1.6.12`, `wireplumber 0.5.21`, `mesa 26.3.2`, `bluez 5.88`, `xwayland 26.1.0`, `flatpak 1.16.6`, `git 2.56.1`, `openssl 3.5.10`, `curl 8.24.0`, `util-linux 2.41.6`, `polkit 128`, `shadow 4.20.5`, `zstd 1.6.0`, `xz 5.8.5`, `expat 2.11.0`, `pcre2 10.50`, `libcap 2.78`, `kmod 34.4`; switched all 204 build stages + `ccache` (`12G`, `CCACHE_NOHASHDIR=1`, fixed `/tmp/lirio-work`) to RAM `tmpfs`

#### Bromélia Desktop Monorepo, Raven-Bromélia, AppImage Deps & Real Plymouth Progress (v0.9.1)
- [x] **Bromélia Desktop monorepo fork (`bromelia/`):** vendored all 19 Cutefish desktop components directly into `bromelia/` with all Lírio patches baked in, Lírio/Bromélia user-facing rebranding (`Settings → About`, compositor notifications, app descriptions), and removal of extra branding wallpapers
- [x] **Native Windows PE runtime (`raven-bromelia`):** merged `raven-roblox-studio` with 439 upstream `mirkobrombin/raven` commits into `bromelia/raven-bromelia/`, built natively into `/System/Libraries/raven-bromelia/` (64-bit & 32-bit guest PE components, DXVK, vkd3d-proton, CPU Skia + Liberation/RavenSans fonts, `evr.dll`, `msdmo.dll`, `mfplat.dll` Media Foundation exports, `ucrtbase` `erff`/`erfcf` + local `ucrtbase.dll` preference) with default prefix `/Apps/Raven/default` and `.exe`/`.msi` double-click integration (`raven-bromelia-open` + `raven-bromelia.desktop`)
- [x] **On-demand AppImage dependency resolver in `lirio-appstore`:** pure C++ Debian Trixie resolver (`Packages.xz` + `Contents-amd64.gz` + `ar` extractor) automatically fetching missing shared libraries (Electron, Tauri/WebKitGTK, GTK3 + GLib schemas, Qt, GLVND) into `/Apps/appimage/deps/lib`
- [x] **Real systemd job-driven Plymouth progress:** `lirio-plymouth-progress` polls systemd `Manager.NJobs` via `busctl` and drives the `lirio` splash bar with `plymouth.use-simpledrm` and a smooth 100% completion handoff before `cutefish-dm` starts
- [x] **Cache-optimal & parallel build pipeline:** reordered `Containerfile.in` so upstream deps sit below Bromélia (`99-cutefish-compositor` last), split `stage-raven-guest` into 3 surgical cache layers (`graphics+roots`, `installer`, `rtl+controls`) + `stage-raven-pe`, added `mold` linker + 36-thread LLVM + parallel `assemble-system.sh` (`zstd -T0` & parallel `strip`) + parallel `localedef`

#### Planned (v0.9.2+)
- [ ] Classic frosted Bromélia compositor aesthetic (removing Liquid Glass refraction/chroma/excess transparency in `bromelia/compositor`)
- [ ] Bromélia Style Bridge (`bromelia-theme-export` from `bromelia/toolkit` `ColorProvider` tokens → full GTK 3/4/libadwaita Bromélia CSS + pure-Qt6 `QCommonStyle` `bromelia-qt-style` / `org.kde.KStyle.Bromelia` Flatpak extension)
- [ ] Encrypted `/Users` home directories tied to login password (`cutefish-dm` integration)
