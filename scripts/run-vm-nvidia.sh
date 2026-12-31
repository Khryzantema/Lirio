#!/usr/bin/env bash
# Boots out/lirio-live.iso and/or DISK_IMG in QEMU (inside the lirio-qemu Docker image)
# with KVM, VirtIO-GPU-GL (NVIDIA or Mesa/AMD/Intel) and evdev keyboard/mouse
# passthrough (Ctrl Left + Ctrl Right toggles Host <-> VM).
#
# Env: RAM (default 16G), CPUS (default 8), ISO (default out/lirio-live.iso; "" for disk-only),
#      DISK_IMG (optional raw disk image), EVDEV (default 1),
#      EVDEV_KBD / EVDEV_MOUSE (space-separated device paths, default auto).
set -euo pipefail

cd "$(dirname "$0")/.."

ISO="${ISO-out/lirio-live.iso}"
DISK_IMG="${DISK_IMG:-}"
RAM="${RAM:-16G}"
CPUS="${CPUS:-8}"
EVDEV="${EVDEV:-1}"
NV_DIR=/tmp/nv-egl

if [ -z "$ISO" ] && [ -z "$DISK_IMG" ]; then
    echo "Erro: informe ISO e/ou DISK_IMG."
    exit 1
fi

EXTRA_MOUNTS=()
BOOT_ARGS=()
if [ -n "$ISO" ]; then
    [ -f "$ISO" ] || { echo "Erro: $ISO não encontrado (rode 'just build-iso')."; exit 1; }
    ISO_ABS="$(realpath "$ISO")"
    EXTRA_MOUNTS+=(-v "$ISO_ABS:/lirio-live.iso:ro")
    BOOT_ARGS+=(-drive id=cd0,file=/lirio-live.iso,media=cdrom,readonly=on,if=none -device ide-cd,drive=cd0,bootindex=1)
fi
if [ -n "$DISK_IMG" ]; then
    [ -f "$DISK_IMG" ] || { echo "Erro: $DISK_IMG não encontrado."; exit 1; }
    DISK_ABS="$(realpath "$DISK_IMG")"
    EXTRA_MOUNTS+=(-v "$DISK_ABS:/disk.img:rw")
    DISK_BOOTINDEX=1
    [ -n "$ISO" ] && DISK_BOOTINDEX=2
    BOOT_ARGS+=(-drive id=hd0,file=/disk.img,format=raw,if=none -device "virtio-blk-pci,drive=hd0,bootindex=$DISK_BOOTINDEX")
fi

# Build the QEMU image once.
if ! docker image inspect lirio-qemu:latest >/dev/null 2>&1; then
    docker build -t lirio-qemu:latest - <<'EOF'
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979
RUN apt-get update && apt-get install -y --no-install-recommends \
    qemu-system-x86 qemu-system-gui ovmf \
    libvirglrenderer1 libgl1 libegl1 libglx-mesa0 libgl1-mesa-dri \
    libgtk-3-0t64 libsdl2-2.0-0 libwayland-egl1 libwayland-client0 \
    && rm -rf /var/lib/apt/lists/*
EOF
fi

DEVICE_ARGS=(--device /dev/kvm --device /dev/dri)
GPU_ARGS=()
GPU_LABEL="Mesa"
if [ -e /dev/nvidia0 ]; then
    GPU_LABEL="NVIDIA"
    rm -rf "$NV_DIR"
    mkdir -p "$NV_DIR/libs" "$NV_DIR/egl_external_platform.d"
    for lib in /System/Libraries/*nvidia*.so* /System/Libraries/libEGL_nvidia* /System/Libraries/libGLX_nvidia*; do
        [ -e "$lib" ] && cp -a "$lib" "$NV_DIR/libs/"
    done
    printf '{"file_format_version":"1.0.0","ICD":{"library_path":"libEGL_nvidia.so.0"}}\n' > "$NV_DIR/10_nvidia.json"
    printf '{"file_format_version":"1.0.0","ICD":{"library_path":"libnvidia-egl-wayland.so.1"}}\n' > "$NV_DIR/egl_external_platform.d/10_nvidia_wayland.json"
    printf '{"file_format_version":"1.0.0","ICD":{"library_path":"libnvidia-egl-gbm.so.1"}}\n' > "$NV_DIR/egl_external_platform.d/15_nvidia_gbm.json"
    for dev in /dev/nvidia0 /dev/nvidiactl /dev/nvidia-modeset /dev/nvidia-uvm; do
        [ -e "$dev" ] && DEVICE_ARGS+=(--device "$dev")
    done
    GPU_ARGS+=(
        -v "$NV_DIR/libs:/nv-libs:ro"
        -v "$NV_DIR/10_nvidia.json:/usr/share/glvnd/egl_vendor.d/10_nvidia.json:ro"
        -v "$NV_DIR/egl_external_platform.d:/usr/share/egl/egl_external_platform.d:ro"
        -e LD_LIBRARY_PATH=/nv-libs
        -e __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json
    )
fi

# evdev: every physical keyboard/mouse by default (virtual ones such as the
# gsr-ui keyboard are skipped because they vanish and break the grab).
QEMU_INPUT=(-device qemu-xhci -device usb-kbd -device usb-mouse)
DISPLAY_OPTS="gtk,gl=on,grab-on-hover=off,show-cursor=off,show-menubar=off"
EVDEV_KBD="${EVDEV_KBD:-}"
EVDEV_MOUSE="${EVDEV_MOUSE:-}"
if [ "$EVDEV" = "1" ]; then
    EVDEV_KBD="${EVDEV_KBD:-$(ls /dev/input/by-id/*-event-kbd 2>/dev/null | xargs -r -n1 realpath | tr '\n' ' ')}"
    EVDEV_MOUSE="${EVDEV_MOUSE:-$(ls /dev/input/by-id/*-event-mouse 2>/dev/null | xargs -r -n1 realpath | tr '\n' ' ')}"
    if [ -n "$EVDEV_KBD" ] && [ -n "$EVDEV_MOUSE" ]; then
        i=0
        for dev in $EVDEV_KBD; do
            DEVICE_ARGS+=(--device "$dev")
            QEMU_INPUT+=(-object "input-linux,id=kbd$i,evdev=$dev,grab_all=on,repeat=on,grab-toggle=ctrl-ctrl")
            i=$((i + 1))
        done
        i=0
        for dev in $EVDEV_MOUSE; do
            DEVICE_ARGS+=(--device "$dev")
            QEMU_INPUT+=(-object "input-linux,id=mouse$i,evdev=$dev")
            i=$((i + 1))
        done
    else
        echo "aviso: teclado/mouse evdev não encontrados; usando virtio-mouse (sem usb-tablet)."
    fi
else
    QEMU_INPUT=(-device qemu-xhci -device usb-kbd -device usb-tablet)
    DISPLAY_OPTS="gtk,gl=on,grab-on-hover=off,show-cursor=on"
fi

echo ">>> ISO: ${ISO_ABS:-none} | Disk: ${DISK_ABS:-none} | RAM: $RAM | CPUs: $CPUS | GPU: $GPU_LABEL | evdev: $EVDEV"
[ "$EVDEV" = "1" ] && echo ">>> Ctrl Esq + Ctrl Dir alterna teclado/mouse entre Host e VM."

mkdir -p /tmp/lirio-vm
rm -f /tmp/lirio-vm/serial.sock

docker rm -f lirio-vm >/dev/null 2>&1 || true
exec docker run --rm --name lirio-vm \
    "${DEVICE_ARGS[@]}" \
    -v /tmp/lirio-vm:/vm-sock \
    -v "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}:/run/user/1000" \
    -v /tmp/.X11-unix:/tmp/.X11-unix \
    "${GPU_ARGS[@]}" \
    "${EXTRA_MOUNTS[@]}" \
    -e XDG_RUNTIME_DIR=/run/user/1000 \
    -e "WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-wayland-0}" \
    -e "DISPLAY=${DISPLAY:-:0}" \
    -e GDK_BACKEND=wayland \
    lirio-qemu:latest \
    qemu-system-x86_64 \
    -enable-kvm -cpu host -m "$RAM" -smp "$CPUS" \
    -device virtio-vga-gl,xres=1280,yres=720 \
    -display "$DISPLAY_OPTS" \
    -serial unix:/vm-sock/serial.sock,server,nowait \
    "${QEMU_INPUT[@]}" \
    -netdev user,id=net0 -device virtio-net-pci,netdev=net0,romfile="" \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
    "${BOOT_ARGS[@]}"
