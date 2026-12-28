PKG_NAME="upower"
PKG_VER="1.90.9"
PKG_EXT="bz2"
PKG_URL="https://gitlab.freedesktop.org/upower/upower/-/archive/v${PKG_VER}/upower-v${PKG_VER}.tar.bz2"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    export GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext"
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --localstatedir=/var \
        --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dman=false -Dgtk-doc=false -Dintrospection=disabled \
        -Didevice=disabled -Dpolkit=enabled \
        -Dsystemdsystemunitdir=/usr/lib/systemd/system \
        -Dudevrulesdir=/usr/lib/udev/rules.d \
        -Dudevhwdbdir=/usr/lib/udev/hwdb.d \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
