PKG_NAME="polkit"
PKG_VER="128"
PKG_EXT="gz"
PKG_URL="https://github.com/polkit-org/polkit/archive/refs/tags/${PKG_VER}.tar.gz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --localstatedir=/var --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsession_tracking=logind -Dauthfw=pam \
        -Dman=false -Dgtk_doc=false -Dintrospection=false \
        -Dtests=false -Dexamples=false -Dlibs-only=false \
        -Dsystemdsystemunitdir=/usr/lib/systemd/system \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
