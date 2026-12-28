PKG_NAME="freetype"
PKG_VER="2.13.3"
PKG_EXT="xz"
PKG_URL="https://downloads.sourceforge.net/freetype/freetype-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dbzip2=enabled -Dpng=enabled -Dzlib=enabled -Dharfbuzz=disabled -Dbrotli=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
