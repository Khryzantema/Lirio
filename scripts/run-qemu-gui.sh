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

KVM_ARGS=(-cpu qemu64,+sse4.2,+popcnt,+ssse3)
if [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
    KVM_ARGS=(-enable-kvm -cpu host)
fi

# Evdev passthrough (Ctrl Esq + Ctrl Dir alterna 100% do teclado/mouse entre Host e VM)
# Desativado por padrão em 'just run-gui'; use 'just run-gui-evdev' (EVDEV=1) para ativar.
EVDEV="${EVDEV:-0}"
INPUT_ARGS=(-device qemu-xhci -device usb-kbd -device usb-tablet)

if [ "$EVDEV" = "1" ]; then
    # Escolhe 1 teclado principal.
    # Se o GPU Screen Recorder (gsr-global-hotkeys) estiver rodando, ele segura EVIOCGRAB no teclado físico
    # e reemite as teclas pelo 'gsr-ui virtual keyboard' — então usamos o virtual keyboard para o grab funcionar.
    if [ -z "${EVDEV_KBD:-}" ]; then
        for sysdev in /sys/class/input/event*/device/name; do
            [ -r "$sysdev" ] || continue
            if grep -qi "gsr-ui virtual keyboard" "$sysdev" 2>/dev/null; then
                evname="$(basename "$(dirname "$(dirname "$sysdev")")")"
                EVDEV_KBD="/dev/input/${evname}"
                break
            fi
        done
    fi
    if [ -z "${EVDEV_KBD:-}" ]; then
        for dev in /dev/input/by-id/*-event-kbd; do
            [ -e "$dev" ] || continue
            case "$dev" in *[Mm][Oo][Uu][Ss][Ee]*|*[Rr]eceiver*) continue ;; esac
            EVDEV_KBD="$dev"
            break
        done
    fi
    if [ -z "${EVDEV_KBD:-}" ]; then
        for dev in /dev/input/by-id/*-event-kbd; do
            [ -e "$dev" ] || continue
            case "$dev" in *[Mm][Oo][Uu][Ss][Ee]*) continue ;; esac
            EVDEV_KBD="$dev"
            break
        done
    fi
    if [ -z "${EVDEV_MOUSE:-}" ]; then
        for dev in /dev/input/by-id/*-event-mouse; do
            [ -e "$dev" ] || continue
            EVDEV_MOUSE="$dev"
            break
        done
    fi

    if [ -z "${EVDEV_KBD:-}" ] || [ -z "${EVDEV_MOUSE:-}" ]; then
        echo "Erro: nenhum teclado/mouse encontrado em /dev/input/by-id/."
        exit 1
    fi
    for dev in "$EVDEV_KBD" "$EVDEV_MOUSE"; do
        if [ ! -r "$dev" ] || [ ! -w "$dev" ]; then
            echo "Erro: sem permissão em $dev (rode: sudo usermod -aG input \$USER e use 'sg input -c \"just run-gui-evdev\"')."
            exit 1
        fi
    done

    EVDEV_TOGGLE="${EVDEV_TOGGLE:-ctrl-ctrl}"
    case "$EVDEV_TOGGLE" in
        ctrl-ctrl|alt-alt|shift-shift|meta-meta|scrolllock|ctrl-scrolllock) ;;
        *)
            echo "Erro: EVDEV_TOGGLE inválido '$EVDEV_TOGGLE'."
            exit 1
            ;;
    esac

    # Escape commas for QEMU property lists
    escaped_kbd="${EVDEV_KBD//,/,,}"
    escaped_mouse="${EVDEV_MOUSE//,/,,}"

    echo ">>> [evdev] Teclado: $EVDEV_KBD"
    echo ">>> [evdev] Mouse:   $EVDEV_MOUSE"
    echo ">>> [evdev] Atalho ($EVDEV_TOGGLE) alterna Host <-> VM."
    INPUT_ARGS=(
        -device qemu-xhci
        -device usb-kbd
        -device usb-mouse
        -object "input-linux,id=kbd1,evdev=${escaped_kbd},grab_all=on,repeat=on,grab-toggle=${EVDEV_TOGGLE}"
        -object "input-linux,id=mouse1,evdev=${escaped_mouse}"
    )
    DISPLAY_ARG="gtk,gl=on,grab-on-hover=off,show-cursor=on"
else
    DISPLAY_ARG="gtk,gl=on,show-cursor=on"
fi

DISK_IMG="${DISK_IMG:-out/disk.img}"
escaped_disk="${DISK_IMG//,/,,}"

if [ "${ISO:-0}" = "1" ]; then
    if [ ! -f "out/lirio-live.iso" ]; then
        echo "Erro: out/lirio-live.iso não encontrado."
        exit 1
    fi
    BOOT_ARGS=(
        -drive id=cd0,file=out/lirio-live.iso,media=cdrom,readonly=on,if=none
        -device ide-cd,drive=cd0,bootindex=1
    )
    if [ -f "$DISK_IMG" ]; then
        BOOT_ARGS+=(
            -drive id=hd0,file="$escaped_disk",format=raw,if=none
            -device virtio-blk-pci,drive=hd0,bootindex=2
        )
    fi
else
    if [ ! -f "$DISK_IMG" ]; then
        echo "Erro: imagem de disco $DISK_IMG não encontrada."
        exit 1
    fi
    BOOT_ARGS=(
        -drive id=hd0,file="$escaped_disk",format=raw,if=none
        -device virtio-blk-pci,drive=hd0,bootindex=1
    )
fi

exec qemu-system-x86_64 \
    "${KVM_ARGS[@]}" \
    -m 8G \
    -smp 4 \
    -device virtio-vga-gl,xres=1280,yres=720 \
    -display "$DISPLAY_ARG" \
    -serial stdio \
    "${INPUT_ARGS[@]}" \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0,romfile="" \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    "${BOOT_ARGS[@]}"
