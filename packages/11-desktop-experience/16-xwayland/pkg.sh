PKG_NAME="xwayland"
PKG_VER="26.1.0"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/xserver/xwayland-${PKG_VER}.tar.xz"
build() {
    export PATH="$STAGE_DIR/usr/bin:$PATH"
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dglamor=true -Dglx=true -Ddri3=true -Dxdmcp=false -Dxselinux=false \
        -Ddocs=false -Ddevel-docs=false -Ddpms=true -Dmitshm=true \
        -Dxvfb=false -Dxkb_dir=/usr/share/X11/xkb -Dxkb_bin_dir=/usr/bin \
        -Dxkb_output_dir=/tmp \
        -Dsha1=libcrypto \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
