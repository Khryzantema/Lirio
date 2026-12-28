PKG_NAME="json-glib"
PKG_VER="1.10.6"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/json-glib/1.10/json-glib-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dintrospection=disabled -Ddocumentation=disabled -Dman=false \
        -Dtests=false -Dinstalled_tests=false -Dnls=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
