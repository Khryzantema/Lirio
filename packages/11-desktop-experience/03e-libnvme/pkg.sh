PKG_NAME="libnvme"
PKG_VER="1.11.1"
PKG_EXT="gz"
PKG_URL="https://github.com/linux-nvme/libnvme/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dpython=disabled -Ddocs=false -Dtests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
