PKG_NAME="libxkbcommon"
PKG_VER="1.7.0"
PKG_EXT="xz"
PKG_URL="https://xkbcommon.org/download/libxkbcommon-${PKG_VER}.tar.xz"
build() {
    for pc in "$STAGE_DIR"/usr/share/pkgconfig/*.pc; do
        [ -f "$pc" ] && sed -i "s|^prefix=.*|prefix=$STAGE_DIR/usr|; s|^datarootdir=//usr|datarootdir=$STAGE_DIR/usr|; s|^pkgdatadir=//usr|pkgdatadir=$STAGE_DIR/usr|" "$pc"
    done
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Denable-x11=false -Denable-wayland=true -Denable-docs=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
