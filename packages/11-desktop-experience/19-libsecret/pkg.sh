PKG_NAME="libsecret"
PKG_VER="0.21.6"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/libsecret/0.21/libsecret-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dmanpage=false -Dgtk_doc=false -Dintrospection=false \
        -Dvapi=false -Dbash_completion=disabled -Dtpm2=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
