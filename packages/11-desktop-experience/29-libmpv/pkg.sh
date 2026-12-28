PKG_NAME="libmpv"
PKG_VER="0.40.0"
PKG_EXT="gz"
PKG_URL="https://deb.debian.org/debian/pool/main/m/mpv/mpv_${PKG_VER}.orig.tar.gz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include -isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/harfbuzz -isystem $STAGE_DIR/usr/include/libdrm" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dlibmpv=true -Dcplayer=false -Dtests=false \
        -Dmanpage-build=disabled -Dhtml-build=disabled -Dpdf-build=disabled \
        -Dlua=disabled -Djavascript=disabled -Dlibbluray=disabled -Ddvdnav=disabled \
        -Dcdda=disabled -Drubberband=disabled -Duchardet=disabled -Dvapoursynth=disabled \
        -Djack=disabled -Dsndio=disabled -Dpulse=disabled \
        -Dpipewire=enabled -Dalsa=enabled -Dwayland=enabled -Dx11=disabled \
        -Degl=enabled -Dgl=enabled -Dvaapi=enabled -Dvulkan=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
