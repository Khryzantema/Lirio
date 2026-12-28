PKG_NAME="oo7"
PKG_VER="0.4.3"
PKG_EXT="gz"
PKG_URL="https://github.com/linux-credentials/oo7/archive/refs/tags/${PKG_VER}.tar.gz"
build() {
    cargo build --release --locked --manifest-path server/Cargo.toml
    install -Dm755 target/release/oo7-daemon "$DESTDIR/usr/bin/oo7-daemon"
    mkdir -p "$DESTDIR/usr/share/dbus-1/services"
    cat > "$DESTDIR/usr/share/dbus-1/services/org.freedesktop.secrets.service" <<'EOF'
[D-BUS Service]
Name=org.freedesktop.secrets
Exec=/System/bin/oo7-daemon
EOF
}
