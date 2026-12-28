PKG_NAME="fribidi"
PKG_VER="1.0.16"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/f/fribidi/fribidi_${PKG_VER}.orig.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Ddocs=false -Dtests=false -Dbin=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
