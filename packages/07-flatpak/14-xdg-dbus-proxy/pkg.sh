PKG_NAME="xdg-dbus-proxy"
PKG_VER="0.1.6"
PKG_EXT="xz"
PKG_URL="https://github.com/flatpak/xdg-dbus-proxy/releases/download/${PKG_VER}/xdg-dbus-proxy-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dman=disabled -Dtests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
