PKG_NAME="libxcb"
PKG_VER="1.17.0"
PKG_EXT="xz"
PKG_URL="https://xorg.freedesktop.org/archive/individual/lib/libxcb-${PKG_VER}.tar.xz"
build() {
    for pc in "$STAGE_DIR"/usr/share/pkgconfig/*.pc; do
        [ -f "$pc" ] && sed -i "s|^prefix=.*|prefix=$STAGE_DIR/usr|" "$pc"
    done
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --without-doxygen --disable-devel-docs
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
