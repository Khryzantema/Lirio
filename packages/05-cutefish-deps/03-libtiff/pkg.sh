PKG_NAME="tiff"
PKG_VER="4.7.0"
PKG_EXT="xz"
PKG_URL="https://download.osgeo.org/libtiff/tiff-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-docs --disable-tests
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
