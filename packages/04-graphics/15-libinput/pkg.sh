PKG_NAME="libinput"
PKG_VER="1.27.1"
PKG_EXT="gz"
PKG_URL="https://gitlab.freedesktop.org/libinput/libinput/-/archive/${PKG_VER}/libinput-${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dlibwacom=false -Ddebug-gui=false -Dtests=false -Ddocumentation=false \
        -Dudev-dir=/usr/lib/udev \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
