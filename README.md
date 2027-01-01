<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="lirio-linux-branding-pack/svg/lirio-logo-horizontal-dark.svg?v=2">
    <img alt="Lírio Linux" src="lirio-linux-branding-pack/svg/lirio-logo-horizontal-light.svg?v=2" width="380" style="max-width:100%;height:auto">
  </picture>
</p>

<p align="center">
  <strong>An independent, immutable Linux desktop distribution with a clean filesystem layout, atomic updates, and the Bromélia Wayland desktop.</strong>
</p>

<p align="center">
  <a href="https://github.com/Khryzantema/Lirio/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/Khryzantema/Lirio?label=release&sort=semver"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-blue.svg"></a>
  <img alt="x86_64 UEFI" src="https://img.shields.io/badge/arch-x86__64%20UEFI-informational">
</p>

<p align="center">
  <img alt="Lírio Linux 1.0.0 — Bromélia Desktop" src="docs/screenshots/desktop.jpg" width="900">
</p>

---

## Features

- **Immutable & Atomic:** Read-only `/System` image with 3-slot A/B/C updates, Ed25519 signature verification, and automatic rollback if a boot fails.
- **Clean Root Layout:** Legacy directories (`/usr`, `/etc`, `/var`, etc.) are hidden at the kernel level (`lirio-hide`) while keeping full Linux compatibility. User data lives in isolated Btrfs subvolumes (`/Users`, `/Apps`, `/AppData`, `/Config`).
- **Bromélia Desktop:** Lightweight Wayland desktop forked from Cutefish Desktop, customized with a Wayland compositor, global menu bar, dock, built-in apps, and Lírio Settings (hardware info, keyboard shortcuts, and `sched_ext` scheduler controls).
- **Apps Ready Out of the Box:** **Lírio AppStore** with Flathub (Flatpak) + drag-and-drop **AppImage** support, **Helium Browser**, **Docker + Distrobox**, and **Raven-Bromélia** (experimental Windows app runtime).
- **Modern Hardware Support:** Linux 7.3 + BORE & `sched_ext` schedulers, Mesa Vulkan, experimental NVIDIA Open support (GTX 16xx / RTX 20xx+, patched with [ogkm-experimental](https://github.com/kakra/ogkm-experimental) for improved VRAM/sysmem handling and Wayland frame pacing), PipeWire audio, Bluetooth, CUPS printing, and MTP.

> [!WARNING]
> **Experimental NVIDIA Support:** NVIDIA GPU support in Lírio Linux uses the open-source kernel modules patched with [ogkm-experimental](https://github.com/kakra/ogkm-experimental) and is **experimental**. It is provided **"as is"** with **no warranty** of any kind, and the Lírio Linux maintainers assume **no responsibility or liability** for any issues, instability, data loss, or problems resulting from its use.

---

## Requirements

- **CPU:** 64-bit (`x86-64-v2` or newer)
- **Firmware:** **UEFI 64-bit** with **Secure Boot disabled**
- **RAM:** 4 GB+ (8 GB recommended)
- **Storage:** 20 GB+

---

## Download & Install

1. Download the Live ISO from [**GitHub Releases**](https://github.com/Khryzantema/Lirio/releases/latest).
2. Flash it to a USB drive using **Ventoy**, **Rufus** (DD mode), **balenaEtcher**, or `dd`.
3. Disable **Secure Boot** in UEFI, boot the USB, and open **Install Lírio Linux**.

---

## Updates & Rollback

Update from **Lírio AppStore → Updates**, or via terminal:

```bash
lirio-update check
sudo lirio-update apply
sudo lirio-update rollback
```

---

## Reporting Issues

Run `lirio-sysinfo` in the terminal and attach the output to your issue — it collects hardware/driver info while automatically stripping private data (hostnames, usernames, IPs, MACs, serials).

---

## Building from Source

Requires Linux `x86_64`, **Docker** (BuildKit), and [**just**](https://github.com/casey/just):

```bash
just build      # Build system.erofs, bzImage, and initramfs
just build-iso  # Build bootable UEFI Live ISO
```

---

## License

Original Lírio Linux code is licensed under the **MIT License** ([LICENSE](LICENSE)). Third-party forks, kernel patches, drivers, firmware, and bundled packages follow their respective licenses ([THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)).
