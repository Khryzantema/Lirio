PKG_NAME="libmtp"
PKG_VER="1.1.23"
PKG_EXT="gz"
PKG_URL="https://github.com/libmtp/libmtp/releases/download/v${PKG_VER}/libmtp-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    PKG_CONFIG_PATH="$STAGE_DIR/usr/lib/pkgconfig:$STAGE_DIR/usr/share/pkgconfig" \
    ./configure \
        --prefix=/usr \
        --libdir=/usr/lib \
        --with-udev=/usr/lib/udev \
        --disable-static \
        --disable-mtpz
    make -j"$(nproc)" -C src
    make -j"$(nproc)" -C util mtp-hotplug mtp-probe
    make DESTDIR="$DESTDIR" -C src install
    install -Dm644 libmtp.pc "$DESTDIR/usr/lib/pkgconfig/libmtp.pc"
    local probe_bin="util/.libs/mtp-probe"
    [ -x "$probe_bin" ] || probe_bin="util/mtp-probe"
    install -Dm755 "$probe_bin" "$DESTDIR/usr/lib/udev/mtp-probe"
    local hotplug_bin="util/.libs/mtp-hotplug"
    [ -x "$hotplug_bin" ] || hotplug_bin="util/mtp-hotplug"
    install -d "$DESTDIR/usr/lib/udev/rules.d"
    "$STAGE_DIR/usr/lib/ld-linux-x86-64.so.2" \
        --library-path "$PWD/src/.libs:$STAGE_DIR/usr/lib" \
        "$hotplug_bin" -u -p"/usr/lib/udev" \
        > "$DESTDIR/usr/lib/udev/rules.d/69-libmtp.rules"
}
