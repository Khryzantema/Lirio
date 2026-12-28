PKG_NAME="libXfont2"
PKG_VER="2.0.7"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/lib/libXfont2-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-devel-docs
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
