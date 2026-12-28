PKG_NAME="libglvnd"
PKG_VER="1.7.0"
PKG_EXT="gz"
PKG_URL="https://gitlab.freedesktop.org/glvnd/libglvnd/-/archive/v${PKG_VER}/libglvnd-v${PKG_VER}.tar.gz"
build() {
    # Remove non-GLVND dispatch libraries from the early VM Mesa build before installing libglvnd
    rm -f "$STAGE_DIR"/usr/lib/libEGL.so* "$STAGE_DIR"/usr/lib/libGLESv2.so* \
          "$STAGE_DIR"/usr/lib/libGLESv1_CM.so* "$STAGE_DIR"/usr/lib/libGL.so* \
          "$STAGE_DIR"/usr/lib/libGLX.so* "$STAGE_DIR"/usr/lib/libGLdispatch.so* \
          "$STAGE_DIR"/usr/lib/libOpenGL.so* \
          "$STAGE_DIR"/usr/lib/pkgconfig/egl.pc "$STAGE_DIR"/usr/lib/pkgconfig/glesv2.pc \
          "$STAGE_DIR"/usr/lib/pkgconfig/gl.pc
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dx11=enabled \
        -Dglx=enabled \
        -Degl=true \
        -Dgles1=true \
        -Dgles2=true \
        -Dheaders=true \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
