#!/usr/bin/env bash
set -euo pipefail

PKGS_DIR="${1:?Uso: $0 <dir-pkgs> <dir-destino>}"
DEST="${2:?Uso: $0 <dir-pkgs> <dir-destino>}"

mkdir -p "$DEST/Defaults/Config"
shopt -s nullglob
pkgs=("$PKGS_DIR"/*.tar.zst)
if [ ${#pkgs[@]} -eq 0 ]; then
    echo "Erro: nenhum pacote *.tar.zst encontrado em $PKGS_DIR."
    exit 1
fi
for pkg in "${pkgs[@]}"; do
    echo ">>> [INSTALANDO] $(basename "$pkg")..."
    tar -I 'zstd -d -T0' -xf "$pkg" -C "$DEST"
done

# Move /usr/* para a raiz do /System (padrão do Lírio)
if [ -d "$DEST/usr" ] && [ ! -L "$DEST/usr" ]; then
    cp -a "$DEST/usr/." "$DEST/"
    rm -rf "$DEST/usr"
fi
if [ -d "$DEST/etc" ] && [ ! -L "$DEST/etc" ]; then
    cp -a "$DEST/etc/." "$DEST/Defaults/Config/"
    rm -rf "$DEST/etc"
fi

# Unifica sbin -> bin, lib64 -> lib e libexec -> lib
if [ -d "$DEST/sbin" ] && [ ! -L "$DEST/sbin" ]; then
    mkdir -p "$DEST/bin"
    cp -a "$DEST/sbin/." "$DEST/bin/"
    rm -rf "$DEST/sbin"
fi
if [ -d "$DEST/lib64" ] && [ ! -L "$DEST/lib64" ]; then
    mkdir -p "$DEST/lib"
    cp -a "$DEST/lib64/." "$DEST/lib/"
    rm -rf "$DEST/lib64"
fi
if [ -d "$DEST/libexec" ] && [ ! -L "$DEST/libexec" ]; then
    mkdir -p "$DEST/lib"
    cp -a "$DEST/libexec/." "$DEST/lib/"
    rm -rf "$DEST/libexec"
fi

# Remove artefatos de desenvolvimento/documentação e diretórios runtime vazios (/var -> /Data, /run -> tmpfs)
rm -rf \
    "$DEST/build" \
    "$DEST/run" \
    "$DEST/var" \
    "$DEST/include" \
    "$DEST/man" \
    "$DEST/lib/pkgconfig" \
    "$DEST/share/pkgconfig" \
    "$DEST/share/aclocal" \
    "$DEST/share/doc" \
    "$DEST/share/man" \
    "$DEST/share/info" \
    "$DEST/share/gtk-doc"
find "$DEST/lib" \( -name '*.a' -o -name '*.la' \) -delete 2>/dev/null || true

# Mantém apenas os 22 idiomas suportados pelo Cutefish/instalador em share/locale
if [ -d "$DEST/share/locale" ]; then
    for loc_dir in "$DEST/share/locale"/*; do
        [ -d "$loc_dir" ] || continue
        loc_base="$(basename "$loc_dir")"
        case "$loc_base" in
            en|en_*|pt|pt_BR|es|es_*|fr|fr_*|de|de_*|it|it_*|nl|nl_*|pl|cs|sv|tr|ru|uk|ar|ja|ko|zh_CN|zh_TW|id|ms|vi|locale.alias)
                ;;
            *)
                rm -rf "$loc_dir"
                ;;
        esac
    done
fi

# Snapshot SUID/SGID regular files BEFORE strip
SUID_LIST=()
if [ -d "$DEST/bin" ] || [ -d "$DEST/lib" ]; then
    mapfile -t SUID_LIST < <(find "$DEST/bin" "$DEST/lib" -type f ! -type l -perm /6000 -printf '%m\t%p\n' 2>/dev/null || true)
fi

# Remove símbolos de debug em paralelo nos N threads (preservando símbolos dinâmicos)
echo ">>> [OTIMIZANDO] Removendo símbolos de debug..."
JOBS="$(nproc)"
find "$DEST/bin" -type f ! -type l -print0 | xargs -0 -r -n 8 -P "$JOBS" strip --strip-unneeded 2>/dev/null || true
find "$DEST/lib" -type f ! -type l -name '*.so*' ! -name 'ld-linux*' -print0 | xargs -0 -r -n 8 -P "$JOBS" strip --strip-debug 2>/dev/null || true
find "$DEST/lib" -type f ! -type l -executable ! -name '*.so*' ! -name 'ld-linux*' -print0 | xargs -0 -r -n 8 -P "$JOBS" strip --strip-unneeded 2>/dev/null || true

# Restaura o bit SUID/SGID exato
for item in "${SUID_LIST[@]}"; do
    [ -z "$item" ] && continue
    mode="${item%%	*}"
    path="${item#*	}"
    if [ -f "$path" ] && [ ! -L "$path" ]; then
        chmod "$mode" "$path"
    fi
done

# Fallback para pacotes essenciais se necessário
for suid_bin in sudo su passwd chsh chfn newgrp gpasswd mount umount fusermount3 pkexec unix_chkpwd; do
    p="$DEST/bin/$suid_bin"
    [ -f "$p" ] && [ ! -L "$p" ] && chmod 4755 "$p"
done
p="$DEST/lib/polkit-1/polkit-agent-helper-1"
[ -f "$p" ] && [ ! -L "$p" ] && chmod 4755 "$p"

# Estrutura 100% Lírio em /System + symlinks POSIX ocultos via .hidden (lirio-hide)
mv "$DEST/bin"   "$DEST/Binaries"
mv "$DEST/lib"   "$DEST/Libraries"
mv "$DEST/share" "$DEST/Resources"

ln -sfn Binaries  "$DEST/bin"
ln -sfn Binaries  "$DEST/sbin"
ln -sfn Libraries "$DEST/lib"
ln -sfn Libraries "$DEST/lib64"
ln -sfn Libraries "$DEST/libexec"
ln -sfn Resources "$DEST/share"

# default.target = graphical (inicia a tela de login cutefish-dm no tty1, sessão no tty2, mantendo tty3 e serial ttyS0 livres)
ln -sfn graphical.target "$DEST/Libraries/systemd/system/default.target"

# ativa o D-Bus de sistema (o logind precisa dele), display manager e serviços de rede/hora
UD="$DEST/Libraries/systemd/system"
mkdir -p "$UD/sockets.target.wants" "$UD/multi-user.target.wants" "$UD/graphical.target.wants" "$UD/sysinit.target.wants" "$UD/getty.target.wants"
ln -sfn ../getty@.service           "$UD/getty.target.wants/getty@tty3.service"
ln -sfn cutefish-dm.service         "$UD/display-manager.service"
ln -sfn ../cutefish-dm.service      "$UD/graphical.target.wants/cutefish-dm.service"
ln -sfn ../dbus.socket              "$UD/sockets.target.wants/dbus.socket"
ln -sfn ../cups.socket              "$UD/sockets.target.wants/cups.socket"
ln -sfn ../dbus.service             "$UD/multi-user.target.wants/dbus.service"
ln -sfn ../NetworkManager.service   "$UD/multi-user.target.wants/NetworkManager.service"
ln -sfn ../iwd.service              "$UD/multi-user.target.wants/iwd.service"
ln -sfn ../bluetooth.service        "$UD/multi-user.target.wants/bluetooth.service"
ln -sfn ../upower.service           "$UD/multi-user.target.wants/upower.service"
ln -sfn ../udisks2.service          "$UD/multi-user.target.wants/udisks2.service"
ln -sfn ../power-profiles-daemon.service "$UD/multi-user.target.wants/power-profiles-daemon.service"
ln -sfn ../systemd-resolved.service "$UD/multi-user.target.wants/systemd-resolved.service"
ln -sfn ../systemd-timesyncd.service "$UD/sysinit.target.wants/systemd-timesyncd.service"
ln -sfn systemd-resolved.service    "$UD/dbus-org.freedesktop.resolve1.service"
ln -sfn systemd-timesyncd.service   "$UD/dbus-org.freedesktop.timesync1.service"

# resolv.conf gerenciado pelo systemd-resolved e fuso horário padrão
ln -sfn /run/systemd/resolve/stub-resolv.conf "$DEST/Defaults/Config/resolv.conf"
ln -sfn /System/Resources/zoneinfo/America/Sao_Paulo "$DEST/Defaults/Config/localtime"

# ativa PipeWire + WirePlumber + D-Bus user socket nas sessões de usuário
USER_UD="$DEST/Libraries/systemd/user"
mkdir -p "$USER_UD/sockets.target.wants" "$USER_UD/pipewire.service.wants"
ln -sfn ../dbus.socket           "$USER_UD/sockets.target.wants/dbus.socket"
ln -sfn ../pipewire.socket       "$USER_UD/sockets.target.wants/pipewire.socket"
ln -sfn ../pipewire-pulse.socket "$USER_UD/sockets.target.wants/pipewire-pulse.socket"
ln -sfn ../wireplumber.service   "$USER_UD/pipewire.service.wants/wireplumber.service"

# O dbus do Lírio usa systemd activation (-Dtraditional_activation=false):
# gera units systemd --user para serviços D-Bus de sessão que não declaram SystemdService=
# (ex.: org.cutefish.FileOperations, org.cutefish.FilePreview, org.freedesktop.FileManager1).
if [ -d "$DEST/Resources/dbus-1/services" ]; then
    for dbus_svc in "$DEST/Resources/dbus-1/services"/*.service; do
        [ -f "$dbus_svc" ] || continue
        grep -q '^SystemdService=' "$dbus_svc" && continue
        bus_name="$(awk -F= '/^Name=/{print $2; exit}' "$dbus_svc")"
        exec_cmd="$(awk -F= '/^Exec=/{sub(/^Exec=/,""); print; exit}' "$dbus_svc")"
        [ -n "$bus_name" ] && [ -n "$exec_cmd" ] || continue
        unit_name="dbus-auto-${bus_name}.service"
        cat > "$USER_UD/$unit_name" <<EOF
[Unit]
Description=D-Bus session service for ${bus_name}
After=dbus.socket

[Service]
Type=dbus
BusName=${bus_name}
ExecStart=${exec_cmd}
EOF
        printf 'SystemdService=%s\n' "$unit_name" >> "$dbus_svc"
    done
fi
