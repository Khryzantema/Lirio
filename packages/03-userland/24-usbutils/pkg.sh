PKG_NAME="usbutils"
PKG_VER="018"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/utils/usb/usbutils/usbutils-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
