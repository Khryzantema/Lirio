PKG_NAME="pipewire"
PKG_VER="1.6.12"
PKG_EXT="gz"
PKG_URL="https://gitlab.freedesktop.org/pipewire/pipewire/-/archive/${PKG_VER}/pipewire-${PKG_VER}.tar.gz"
build() {
    rm -f /build/out/pkgs/pipewire-*.tar.zst
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsession-managers=[] \
        -Dalsa=enabled -Dpipewire-alsa=enabled \
        -Ddbus=enabled -Dlibsystemd=enabled -Dsystemd-user-service=enabled -Dudev=enabled \
        -Dbluez5=enabled -Dbluez5-codec-opus=disabled \
        -Dbluez5-backend-hsp-native=enabled -Dbluez5-backend-hfp-native=enabled \
        -Dbluez5-codec-aac=disabled -Dbluez5-codec-aptx=disabled \
        -Dbluez5-codec-ldac=disabled -Dbluez5-codec-lc3=disabled -Dbluez5-codec-lc3plus=disabled \
        -Djack=disabled -Dpipewire-jack=disabled \
        -Dpipewire-v4l2=disabled -Dv4l2=disabled -Dlibcamera=disabled \
        -Dgstreamer=disabled -Dffmpeg=disabled -Dvulkan=disabled \
        -Dx11=disabled -Dx11-xfixes=disabled -Dlibcanberra=disabled \
        -Dsdl2=disabled -Dsndfile=disabled -Dlibpulse=disabled \
        -Davahi=disabled -Droc=disabled -Draop=disabled -Dlv2=disabled \
        -Dlibffado=disabled -Dflatpak=disabled -Dselinux=disabled \
        -Ddocs=disabled -Dman=disabled -Dtests=disabled -Dexamples=disabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
