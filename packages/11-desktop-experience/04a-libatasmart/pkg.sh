PKG_NAME="libatasmart"
PKG_VER="0.19"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/liba/libatasmart/libatasmart_${PKG_VER}.orig.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
