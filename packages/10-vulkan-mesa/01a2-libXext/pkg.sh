PKG_NAME="libXext"
PKG_VER="1.3.6"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/lib/libXext-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-specs
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
