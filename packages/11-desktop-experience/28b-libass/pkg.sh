PKG_NAME="libass"
PKG_VER="0.17.3"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/liba/libass/libass_${PKG_VER}.orig.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include -isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/harfbuzz -isystem $STAGE_DIR/usr/include/fribidi" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-asm
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
