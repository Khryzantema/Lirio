PKG_NAME="libdrm"
PKG_VER="2.4.134"
PKG_EXT="xz"
PKG_URL="https://dri.freedesktop.org/libdrm/libdrm-${PKG_VER}.tar.xz"
build() {
    rm -f /build/out/pkgs/libdrm-*.tar.zst
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dudev=true -Dvalgrind=disabled -Dman-pages=disabled -Dtests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
