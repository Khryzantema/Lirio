PKG_NAME="libXrender"
PKG_VER="0.9.12"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/lib/libXrender-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
