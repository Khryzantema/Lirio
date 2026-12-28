PKG_NAME="Linux-PAM"
PKG_VER="1.7.0"
PKG_EXT="xz"
PKG_URL="https://github.com/linux-pam/linux-pam/releases/download/v${PKG_VER}/Linux-PAM-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Ddocs=disabled -Dnis=disabled -Daudit=disabled -Dselinux=disabled \
        -Dlogind=disabled -Deconf=disabled -Dopenssl=disabled \
        -Dpam_userdb=disabled -Dpam_lastlog=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
