PKG_NAME="iputils"
PKG_VER="20250605"
PKG_EXT="gz"
PKG_URL="https://github.com/iputils/iputils/archive/refs/tags/${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DBUILD_MANS=false -DBUILD_HTML_MANS=false \
        -DUSE_IDN=false -DUSE_GETTEXT=false \
        -DNO_SETCAP_OR_SUID=true \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
