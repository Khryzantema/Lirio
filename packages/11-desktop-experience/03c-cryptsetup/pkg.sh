PKG_NAME="cryptsetup"
PKG_VER="2.7.5"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/utils/cryptsetup/v2.7/cryptsetup-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sbindir=/usr/bin \
        --with-crypto_backend=openssl --disable-asciidoc --disable-ssh-token \
        --disable-static --disable-nls
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
