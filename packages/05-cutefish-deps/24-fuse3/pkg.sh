PKG_NAME="fuse"
PKG_VER="3.16.2"
PKG_EXT="gz"
PKG_URL="https://github.com/libfuse/libfuse/releases/download/fuse-${PKG_VER}/fuse-${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dudevrulesdir=/usr/lib/udev/rules.d \
        -Dinitscriptdir= -Dexamples=false -Dtests=false -Duseroot=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
