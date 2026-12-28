#!/usr/bin/env bash
set -euo pipefail

# Pre-flight checks
for f in out/bzImage out/initramfs.cpio.gz out/system.erofs; do
    if [ ! -f "$f" ]; then
        echo "Erro: $f não encontrado. Execute a build primeiro."
        exit 1
    fi
done

if [ ! -f "/usr/lib/systemd/boot/efi/systemd-bootx64.efi" ]; then
    echo "Erro: /usr/lib/systemd/boot/efi/systemd-bootx64.efi não encontrado."
    exit 1
fi

sys_size=$(stat -c %s "out/system.erofs" 2>/dev/null || stat -f %z "out/system.erofs")
if [ "$sys_size" -gt 2147483648 ]; then
    echo "Erro: out/system.erofs excede 2 GiB ($sys_size bytes)."
    exit 1
fi

IMG="out/disk.img"
mkdir -p out
rm -f "$IMG"

truncate -s 8G "$IMG"

sgdisk --zap-all "$IMG"
sgdisk -n 1:0:+512M -t 1:ef00 -c 1:"EFI"      "$IMG"
sgdisk -n 2:0:+2G   -t 2:8300 -c 2:"SYSTEM_A" "$IMG"
sgdisk -n 3:0:+2G   -t 3:8300 -c 3:"SYSTEM_B" "$IMG"
sgdisk -n 4:0:+2G   -t 4:8300 -c 4:"SYSTEM_C" "$IMG"
sgdisk -n 5:0:0     -t 5:8300 -c 5:"PERSIST"  "$IMG"

LOOP=$(losetup --find --show --partscan "$IMG")
MNT_DIR="$(mktemp -d)"

cleanup() {
    umount -R "$MNT_DIR/efi" 2>/dev/null || true
    umount -R "$MNT_DIR/persist" 2>/dev/null || true
    [ -n "${LOOP:-}" ] && losetup -d "$LOOP" 2>/dev/null || true
    rm -rf "$MNT_DIR"
}
trap cleanup EXIT

# udevadm settle with fallback polling
if command -v udevadm >/dev/null 2>&1; then
    udevadm settle || true
fi
for _ in {1..20}; do
    [ -b "${LOOP}p1" ] && [ -b "${LOOP}p5" ] && break
    sleep 0.2
done

mkfs.vfat -F 32 -n EFI "${LOOP}p1"
mkdir -p "$MNT_DIR/efi"
mount "${LOOP}p1" "$MNT_DIR/efi"

mkdir -p "$MNT_DIR/efi/EFI/BOOT" "$MNT_DIR/efi/loader/entries"
cp /usr/lib/systemd/boot/efi/systemd-bootx64.efi "$MNT_DIR/efi/EFI/BOOT/BOOTX64.EFI"
printf '\\EFI\\BOOT\\BOOTX64.EFI\n' > "$MNT_DIR/efi/startup.nsh"
cp out/bzImage "$MNT_DIR/efi/vmlinuz-a"
cp out/initramfs.cpio.gz "$MNT_DIR/efi/initramfs-a.img"

cat << 'LOADER' > "$MNT_DIR/efi/loader/loader.conf"
default slot-a*.conf
timeout 3
console-mode auto
LOADER

cat << 'ENTRY' > "$MNT_DIR/efi/loader/entries/slot-a.conf"
title   Lirio Linux (Slot A)
linux   /vmlinuz-a
initrd  /initramfs-a.img
options root=PARTLABEL=SYSTEM_A console=ttyS0 console=tty0 nouveau.atomic=1 nouveau.config=NvGspRm=1 selinux=0 systemd.gpt_auto=0
ENTRY

dd if=out/system.erofs of="${LOOP}p2" bs=4M status=progress

mkfs.btrfs -f -L PERSIST "${LOOP}p5"
mkdir -p "$MNT_DIR/persist"
mount "${LOOP}p5" "$MNT_DIR/persist"
for sv in @config @apps @users @data @docker @appdata; do
    btrfs subvolume create "$MNT_DIR/persist/$sv"
done

echo ">>> Imagem do Lírio pronta em $IMG"
if [ -n "${SUDO_UID:-}" ] && [ -n "${SUDO_GID:-}" ]; then
    chown "$SUDO_UID:$SUDO_GID" "$IMG"
fi
