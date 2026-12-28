#!/usr/bin/env bash
set -euo pipefail

OVMF_CODE=""
for path in \
    /usr/share/OVMF/OVMF_CODE_4M.fd \
    /usr/share/OVMF/OVMF_CODE.fd \
    /usr/share/edk2/x64/OVMF_CODE.fd \
    /usr/share/edk2-ovmf/x64/OVMF_CODE.fd; do
    [ -f "$path" ] && OVMF_CODE="$path" && break
done

if [ -z "$OVMF_CODE" ]; then
    echo "Erro: instale o pacote 'ovmf' (Debian/Ubuntu) ou 'edk2-ovmf' (Arch/Fedora)."
    exit 1
fi

KVM_FLAG="-cpu qemu64,+sse4.2,+popcnt,+ssse3"
[ -r /dev/kvm ] && [ -w /dev/kvm ] && KVM_FLAG="-enable-kvm -cpu host"

exec qemu-system-x86_64 \
    $KVM_FLAG \
    -m 2G \
    -nographic \
    -nic user,model=virtio-net-pci \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive file=out/disk.img,format=raw,if=virtio
