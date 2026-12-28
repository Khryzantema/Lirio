PKG_NAME="libostree"
PKG_VER="2025.1"
PKG_EXT="xz"
PKG_URL="https://github.com/ostreedev/ostree/releases/download/v${PKG_VER}/libostree-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    GPGRT_CONFIG="$STAGE_DIR/usr/bin/gpgrt-config" \
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    CFLAGS="$CFLAGS -Wno-error=shadow" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --localstatedir=/var \
        --disable-static --disable-man --disable-gtk-doc --enable-introspection=no \
        --disable-glibtest \
        --with-curl --without-soup --without-soup3 --with-openssl \
        --with-ed25519-libsodium=no --with-dracut=no --with-mkinitcpio=no \
        --with-selinux=no --with-avahi=no --with-libsystemd=yes \
        --with-gpgme-prefix="$STAGE_DIR/usr"
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
