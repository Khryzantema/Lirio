PKG_NAME="libXau"
PKG_VER="1.0.12"
PKG_EXT="xz"
PKG_URL="https://www.x.org/pub/individual/lib/libXau-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
