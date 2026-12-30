<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="lirio-linux-branding-pack/svg/lirio-logo-horizontal-dark.svg?v=2">
    <img alt="Lírio Linux" src="lirio-linux-branding-pack/svg/lirio-logo-horizontal-light.svg?v=2" width="420" style="max-width:100%;height:auto">
  </picture>
</p>

<p align="center">
  <strong>An independent, immutable Linux desktop distribution with a clean filesystem layout, atomic A/B/C updates, and the Bromélia Wayland desktop.</strong>
</p>

<p align="center">
  <a href="https://github.com/Khryzantema/Lirio/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/Khryzantema/Lirio?label=release"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-blue.svg"></a>
  <img alt="Architecture: x86_64 UEFI" src="https://img.shields.io/badge/arch-x86__64%20UEFI-informational">
</p>

---

## Highlights

- **Immutable `/System` + 3-Slot A/B/C Atomic Updates:** Read-only Zstd-compressed **EROFS** system image with three rotating slots (`SYSTEM_A`, `SYSTEM_B`, `SYSTEM_C`), automatic `systemd-boot` rollback on boot failure, SHA-256 verification, and **Ed25519 cryptographic signature verification** on every release manifest.
- **Clean Root Filesystem (`lirio-hide`):** Custom Linux kernel patch that hides legacy FHS directories (`/usr`, `/etc`, `/var`, `/proc`, etc.) from root listings while maintaining full POSIX compatibility through invisible symlinks. Persistent data is cleanly isolated in dedicated **Btrfs** subvolumes (`/Config`, `/Apps`, `/Users`, `/AppData`, `/Data/docker`).
- **Bromélia Desktop (Wayland):** Native Wayland desktop environment with Light/Dark mode, accent colors, live theme synchronization for GTK 3/4 and Qt/KDE apps, XWayland for legacy X11 apps and games, and a full built-in app suite (Settings, File Manager, Terminal, Text Editor, Calculator, Calendar, Clock, System Monitor, Disk Utility, Video Player, Preview).
- **Lírio AppStore, Flatpak & AppImage:** Flathub pre-configured out of the box plus drag-and-drop **AppImage** installation (with automatic FUSE2→FUSE3 runtime conversion, on-demand dependency resolution, and update checking), **Helium Browser** pre-installed, and **Docker Engine + Buildx + Distrobox** ready on first boot.
- **Modern Kernel, Schedulers & Drivers:** Linux **7.3.7** (`x86-64-v2`) with **BORE 7.0.4** and **`sched_ext`** (including custom **Lírio Turbo** and **Lírio Low-Latency** schedulers selectable live in *Settings → Scheduler*), **Mesa 26.3.2** (RADV, ANV, NVK, Iris, RadeonSI, Crocus), **NVIDIA Open 620.85.02** (Turing+ GPUs with slot-pinned Flatpak GL runtimes), PipeWire + WirePlumber (`SBC-XQ`, high-quality resampling), CUPS printing, MTP phone mounting, USB tethering, Bluetooth, gamepads and racing wheels (`hid-universal-pidff`).
- **Raven-Bromélia (Experimental):** Integrated native Windows PE runtime over Wayland and Vulkan (DXVK + vkd3d-proton).

---

## System Requirements

| Requirement | Specification |
| --- | --- |
| **Architecture** | 64-bit `x86-64-v2` or newer (Intel Nehalem / AMD Bulldozer and newer) |
| **Firmware** | **64-bit UEFI** required (Legacy BIOS / CSM is not supported) |
| **Secure Boot** | **Must be disabled** in UEFI settings |
| **GPU** | AMD, Intel, or NVIDIA Turing+ (GTX 16xx / RTX 20xx–50xx via `nvidia-open`; older GPUs use Nouveau or software rendering) |
| **RAM** | 4 GB minimum (8 GB+ recommended) |
| **Storage** | 20 GB minimum (40 GB+ recommended for apps and updates) |

---

## Download & Installation

1. Download the latest Live ISO (`lirio-*-x86_64.iso`) from [**GitHub Releases**](https://github.com/Khryzantema/Lirio/releases/latest).
2. Write the ISO to a USB drive using **Ventoy**, **Rufus** (DD mode), **balenaEtcher**, or `dd`:
   ```bash
   sudo dd if=lirio-1.0.0-x86_64.iso of=/dev/sdX bs=4M status=progress oflag=sync
   ```
3. Disable **Secure Boot** in your UEFI firmware settings and boot from the USB drive.
4. From the Live desktop, open **Install Lírio Linux** (or run `lirio-install` in the terminal) to install to disk with the GPT A/B/C + Btrfs layout.

---

## Updating & Rollback

System updates can be installed from **Lírio AppStore → Updates** or via the command line:

```bash
# Check for signed updates
lirio-update check

# Download, verify Ed25519 signature + SHA-256, and flash to the inactive slot
sudo lirio-update apply

# Check active and fallback slots
sudo lirio-update status

# Roll back to a previous slot if needed
sudo lirio-update rollback
```

If an updated slot fails to boot 3 times, `systemd-boot` automatically falls back to the previous working slot.

---

## Reporting Bugs & Hardware Issues

When opening an issue on GitHub, run the built-in diagnostic script in the terminal and attach the output (or a photo of it):

```bash
lirio-sysinfo
```

`lirio-sysinfo` collects CPU, GPU, motherboard, RAM, storage, Wi-Fi/Ethernet, audio, USB devices, and active scheduler information while automatically omitting private data (usernames, hostnames, IP/MAC addresses, and serial numbers).

---

## Building from Source

Requires Linux `x86_64`, **Docker** with BuildKit enabled, and [**just**](https://github.com/casey/just).

```bash
# Generate Containerfile and build bzImage, initramfs.cpio.gz, and system.erofs into ./out
just build

# Build the bootable UEFI Live ISO (./out/lirio-live.iso)
just build-iso

# Package a release manifest in ./out/release/
just release

# Build and apply locally to the inactive slot on an installed Lírio system
just apply
```

---

## License

- **Original Lírio Linux code and tooling** are licensed under the **MIT License** — see [LICENSE](LICENSE).
- **Kernel patches (`lirio-hide`), vendored forks (`bromelia/`), drivers, firmware, and bundled packages** retain their respective upstream open-source and redistributable licenses — see [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
