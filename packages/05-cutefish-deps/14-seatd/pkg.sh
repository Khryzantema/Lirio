PKG_NAME="seatd"
PKG_VER="0.9.1"
PKG_EXT="gz"
PKG_URL="https://git.sr.ht/~kennylevinsen/seatd/archive/${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dlibseat-logind=systemd -Dlibseat-seatd=enabled -Dserver=enabled \
        -Dman-pages=disabled -Dexamples=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
