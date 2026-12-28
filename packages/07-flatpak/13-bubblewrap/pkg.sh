PKG_NAME="bubblewrap"
PKG_VER="0.11.0"
PKG_EXT="xz"
PKG_URL="https://github.com/containers/bubblewrap/releases/download/v${PKG_VER}/bubblewrap-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dselinux=disabled -Dman=disabled -Dtests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
