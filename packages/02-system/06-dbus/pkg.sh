PKG_NAME="dbus"
PKG_VER="1.16.2"
PKG_EXT="xz"
PKG_URL="https://dbus.freedesktop.org/releases/dbus/dbus-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --localstatedir=/var --buildtype=release --wrap-mode=nofallback \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsystemd=enabled -Dtraditional_activation=false \
        -Dsystemd_system_unitdir=/usr/lib/systemd/system \
        -Dsystemd_user_unitdir=/usr/lib/systemd/user \
        -Dx11_autolaunch=disabled -Dxml_docs=disabled -Ddoxygen_docs=disabled \
        -Dducktype_docs=disabled -Dqt_help=disabled -Dselinux=disabled \
        -Dapparmor=disabled -Dlibaudit=disabled -Dmodular_tests=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
