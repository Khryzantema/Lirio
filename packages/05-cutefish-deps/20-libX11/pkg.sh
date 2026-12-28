PKG_NAME="libX11"
PKG_VER="1.8.11"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/lib/libX11-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-specs --without-xmlto --without-fop --without-xsltproc
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
