PKG_NAME="iwd"
PKG_VER="3.12"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/network/wireless/iwd-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include -I$STAGE_DIR/usr/include/ncursesw" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --libexecdir=/usr/lib/iwd \
        --sysconfdir=/etc --localstatedir=/var \
        --enable-external-ell \
        --enable-systemd-service \
        --with-systemd-unitdir=/usr/lib/systemd/system \
        --with-dbus-datadir=/usr/share \
        --disable-manual-pages \
        --disable-wired
    make
    make DESTDIR="$DESTDIR" install
}
