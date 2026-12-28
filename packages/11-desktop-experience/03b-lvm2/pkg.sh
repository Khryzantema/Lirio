PKG_NAME="LVM2"
PKG_VER="2.03.30"
PKG_EXT="tgz"
PKG_URL="https://sourceware.org/pub/lvm2/LVM2.${PKG_VER}.tgz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sbindir=/usr/bin \
        --enable-pkgconfig --enable-udev_sync --disable-selinux --disable-readline
    make device-mapper
    make -j1 DESTDIR="$DESTDIR" install_device-mapper
}
