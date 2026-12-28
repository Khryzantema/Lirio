PKG_NAME="libva"
PKG_VER="2.22.0"
PKG_EXT="gz"
PKG_URL="https://github.com/intel/libva/archive/refs/tags/${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dwith_x11=no -Dwith_wayland=yes -Dwith_glx=no -Denable_docs=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
