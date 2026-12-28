---
name: lirio-qemu-verify
description: >-
  Fast headless QEMU verification for Lírio Linux Live ISO and installed disk images.
  Use whenever you need to verify services, binaries, permissions, locales, or boot state inside Lírio in ~5 seconds.
---

# Lírio Headless QEMU Verification

Instead of writing ad-hoc Python QEMU scripts, run the reusable script bundled with this skill:

```bash
python3 .agents/skills/lirio-qemu-verify/scripts/verify-qemu.py "<command>"
```

## Common Examples

- **Verify systemd units & services in Live ISO:**
  ```bash
  python3 .agents/skills/lirio-qemu-verify/scripts/verify-qemu.py "systemctl --failed --no-pager; systemctl is-active accounts-daemon udisks2 nftables"
  ```
- **Verify SUID binaries, Fastfetch, locales, or Live files:**
  ```bash
  python3 .agents/skills/lirio-qemu-verify/scripts/verify-qemu.py "stat -c '%a %n' /System/Binaries/fusermount3 /System/Binaries/sudo; fastfetch --logo none | grep Packages"
  ```
- **Test with an extra blank disk attached (e.g. `lsblk` / installer checks):**
  ```bash
  truncate -s 12G /tmp/test.img
  python3 .agents/skills/lirio-qemu-verify/scripts/verify-qemu.py --extra-disk /tmp/test.img "lsblk -dJbo NAME,SIZE,MODEL,TRAN,RM,TYPE"
  rm -f /tmp/test.img
  ```
- **Boot an installed disk image:**
  ```bash
  python3 .agents/skills/lirio-qemu-verify/scripts/verify-qemu.py --disk out/install-test.img "cat /etc/os-release; ls -la /Users"
  ```

## Notes
- The Live user `guest` has passwordless login and `fish` as default shell (`command -v` instead of `which`).
- Do **not** use `sudo` on the host (`just build-image` requires passwordless sudo which is not enabled).
