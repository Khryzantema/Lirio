PKG_NAME="libplacebo"
PKG_VER="7.349.0"
PKG_EXT="gz"
PKG_URL="https://deb.debian.org/debian/pool/main/libp/libplacebo/libplacebo_${PKG_VER}.orig.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dcpp_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dcpp_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dvulkan=disabled -Dopengl=disabled -Dlcms=enabled \
        -Ddemos=false -Dtests=false -Dbench=false -Dfuzz=false \
        -Dshaderc=disabled -Dglslang=disabled -Dd3d11=disabled \
        -Dlibdovi=disabled -Dxxhash=disabled -Dunwind=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
