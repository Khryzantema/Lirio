PKG_NAME="libgudev"
PKG_VER="238"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/libgudev/${PKG_VER}/libgudev-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dtests=disabled -Dvapi=disabled -Dgtk_doc=false -Dintrospection=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
