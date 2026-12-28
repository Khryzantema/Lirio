PKG_NAME="pixman"
PKG_VER="0.44.2"
PKG_EXT="gz"
PKG_URL="https://www.cairographics.org/releases/pixman-${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dtests=disabled -Ddemos=disabled -Dgtk=disabled -Dlibpng=enabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
