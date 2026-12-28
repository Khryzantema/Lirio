PKG_NAME="glib"
PKG_VER="2.90.3"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/glib/2.90/glib-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release --wrap-mode=nofallback \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dselinux=disabled -Dlibelf=disabled -Dman-pages=disabled \
        -Ddocumentation=false -Dtests=false -Dinstalled_tests=false \
        -Dnls=disabled -Dintrospection=disabled -Dsysprof=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
