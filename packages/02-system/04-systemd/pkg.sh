PKG_NAME="systemd"
PKG_VER="263"
PKG_EXT="gz"
PKG_URL="https://github.com/systemd/systemd/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --localstatedir=/var --buildtype=release -Dmode=release \
        -Dc_args="-idirafter $STAGE_DIR/usr/include -Wno-error=override-init" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dfirstboot=false -Dldconfig=false -Dsysusers=false -Dman=disabled \
        -Dhtml=disabled -Dtests=false -Dtranslations=false -Dukify=disabled \
        -Dbootloader=disabled -Dselinux=disabled -Dapparmor=disabled \
        -Dpam=enabled -Dseccomp=disabled -Daudit=disabled -Dacl=disabled \
        -Dgcrypt=disabled -Dp11kit=disabled -Dopenssl=disabled \
        -Delfutils=disabled -Dlibcryptsetup=disabled -Dlibcurl=disabled \
        -Dlibfido2=disabled -Dmicrohttpd=disabled -Dpwquality=disabled \
        -Dqrencode=disabled -Dtpm2=disabled -Dxkbcommon=disabled \
        -Dkmod=enabled -Dlibarchive=disabled -Dlibidn2=disabled \
        -Dzstd=enabled -Dzlib=enabled -Dxz=enabled -Dblkid=enabled \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
