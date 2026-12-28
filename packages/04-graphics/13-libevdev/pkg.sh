PKG_NAME="libevdev"
PKG_VER="1.13.4"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/libe/libevdev/libevdev_${PKG_VER}+dfsg.orig.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Ddocumentation=disabled -Dtests=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
