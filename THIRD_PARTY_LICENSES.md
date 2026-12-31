# Licensing & Third-Party Notices

## Original Lírio Linux Code

All original Lírio Linux code and tooling in this repository — including build scripts (`scripts/`, `packages/`, `Containerfile.in`, `justfile`), `initramfs/`, `rootfs/`, `tools/lirio-install/`, `tools/lirio-install-gui/`, `tools/lirio-appstore/`, `tools/lirio-splash/`, `tools/lirio-hwinfo/`, and `tools/scx-lirio/` — is licensed under the **MIT License** (see [LICENSE](LICENSE)), wherever applicable.

## Vendored Forks & Kernel Patches

Components derived from upstream open-source projects retain their original licenses:

- **Linux Kernel & patches (`kernel/`, including `lirio-hide`):** Licensed under **GPL-2.0-only**, matching the Linux kernel.
- **Bromélia Desktop (`bromelia/`):** Fork of Cutefish Desktop components. Each subdirectory preserves its original `LICENSE` file (primarily GPL-3.0, plus component-specific notices such as `LICENSE.apsl`, `LICENSE.chromium`, and `LICENSE.sommelier` in `bromelia/compositor/`).
- **Raven-Bromélia (`bromelia/raven-bromelia/`):** Preserves its upstream license and third-party attributions in `bromelia/raven-bromelia/LICENSE` and `bromelia/raven-bromelia/LICENSES.md`.

## System Packages, Drivers, Firmware & Fonts

Binary system images (`system.erofs`) and Live ISOs (`lirio-live.iso`) assemble open-source and redistributable upstream packages under their respective licenses, including:

- **Core system & userspace:** glibc, systemd, util-linux, coreutils, PipeWire, WirePlumber, Wayland, XWayland, Mesa, Flatpak, Docker Engine, and others under GPL, LGPL, MIT, BSD, and Apache-2.0 licenses.
- **GPU & hardware support:** `nvidia-open` kernel modules with the `kakra/ogkm-experimental` / `gulafaran/open-gpu-kernel-modules` patch series (dual MIT/GPL-2.0), plus redistributable firmware from `linux-firmware`, `intel-ucode`, `amd-ucode`, and `sof-bin`.
- **Fonts:** Redistributable open-license font families only (SIL OFL, Apache-2.0, MIT, Bitstream Vera), including Inter, Noto, DejaVu, Liberation 2, Carlito, Caladea, JetBrains Mono, Fira Code, Roboto, Open Sans, Cantarell, Droid Fallback, NanumGothic, Symbola, and Nerd Fonts Symbols Only.

## Source Availability

All build recipes, pinned upstream versions, kernel configuration, and patches required to reproduce any Lírio Linux release are published directly in this repository.
