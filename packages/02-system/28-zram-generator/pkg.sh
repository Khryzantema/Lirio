PKG_NAME="zram-generator"
PKG_VER="1.2.1"
PKG_EXT="gz"
PKG_URL="https://github.com/systemd/zram-generator/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    SYSTEMD_UTIL_DIR=/usr/lib/systemd cargo build --release
    install -Dm755 target/release/zram-generator \
        "$DESTDIR/usr/lib/systemd/system-generators/zram-generator"
    sed 's|@SYSTEMD_SYSTEM_GENERATOR_DIR@|/usr/lib/systemd/system-generators|g' \
        units/systemd-zram-setup@.service.in \
        > "$DESTDIR/systemd-zram-setup@.service"
    install -Dm644 "$DESTDIR/systemd-zram-setup@.service" \
        "$DESTDIR/usr/lib/systemd/system/systemd-zram-setup@.service"
    rm -f "$DESTDIR/systemd-zram-setup@.service"
}
