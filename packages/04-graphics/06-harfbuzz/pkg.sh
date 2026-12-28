PKG_NAME="harfbuzz"
PKG_VER="10.2.0"
PKG_EXT="xz"
PKG_URL="https://github.com/harfbuzz/harfbuzz/releases/download/${PKG_VER}/harfbuzz-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dcpp_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dcpp_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dfreetype=enabled -Dglib=enabled -Dicu=enabled \
        -Dcairo=disabled -Dgraphite2=disabled -Dgobject=disabled \
        -Dintrospection=disabled -Ddocs=disabled -Dtests=disabled -Dbenchmark=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
