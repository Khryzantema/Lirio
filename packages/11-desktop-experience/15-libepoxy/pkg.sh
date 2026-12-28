PKG_NAME="libepoxy"
PKG_VER="1.5.10"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/libepoxy/1.5/libepoxy-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Degl=yes -Dglx=no -Dx11=false -Dtests=false -Ddocs=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
