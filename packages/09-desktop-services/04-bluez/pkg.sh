PKG_NAME="bluez"
PKG_VER="5.88"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/bluetooth/bluez-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    # Fix upstream BlueZ 5.88 bug: bt_ad_has_data returns struct bt_ad_data*, not bool
    sed -i '/bt_ad_has_data/,/^}/ s/return false;/return NULL;/' src/shared/ad.c
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --localstatedir=/var \
        --enable-library --disable-manpages --disable-cups --disable-obex \
        --disable-mesh --disable-midi --disable-testing \
        --with-systemdsystemunitdir=/usr/lib/systemd/system \
        --with-systemduserunitdir=/usr/lib/systemd/user \
        --with-udevdir=/usr/lib/udev
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
