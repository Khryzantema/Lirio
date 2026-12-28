PKG_NAME="cups"
PKG_VER="2.4.21"
PKG_EXT="gz"
PKG_URL="https://github.com/OpenPrinting/cups/releases/download/v${PKG_VER}/cups-${PKG_VER}-source.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    PKG_CONFIG_PATH="$STAGE_DIR/usr/lib/pkgconfig:$STAGE_DIR/usr/share/pkgconfig" \
    DSOFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure \
        --prefix=/usr \
        --libdir=/usr/lib \
        --sysconfdir=/etc \
        --localstatedir=/var \
        --with-rundir=/run/cups \
        --with-cups-user=lp \
        --with-cups-group=lp \
        --with-system-groups="wheel" \
        --with-ondemand=systemd \
        --with-systemd=/usr/lib/systemd/system \
        --enable-dbus \
        --enable-libusb \
        --enable-pam \
        --enable-tls=openssl \
        --disable-gssapi \
        --disable-avahi \
        --disable-dnssd \
        --disable-static \
        --without-rcdir
    make -j"$(nproc)"
    make DSTROOT="$DESTDIR" install
    # Remove init.d / man / exemplos desnecessários
    rm -rf "$DESTDIR/etc/init.d" "$DESTDIR/etc/rc*.d" "$DESTDIR/usr/share/doc/cups"
}
