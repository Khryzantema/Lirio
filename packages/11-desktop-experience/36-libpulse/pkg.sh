PKG_NAME="libpulse"
PKG_VER="17.0"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/p/pulseaudio/pulseaudio_${PKG_VER}+dfsg1.orig.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Ddaemon=false \
        -Dclient=true \
        -Ddbus=disabled \
        -Dglib=disabled \
        -Dgtk=disabled \
        -Dasyncns=disabled \
        -Dvalgrind=disabled \
        -Dx11=disabled \
        -Dtests=false \
        -Ddoxygen=false \
        -Dman=false \
        -Dbashcompletiondir=no \
        -Dzshcompletiondir=no \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
