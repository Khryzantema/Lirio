PKG_NAME="libblockdev"
PKG_VER="3.2.1"
PKG_EXT="gz"
PKG_URL="https://github.com/storaged-project/libblockdev/releases/download/${PKG_VER}/libblockdev-${PKG_VER}.tar.gz"
build() {
    export CPATH="$STAGE_DIR/usr/include"
    CFLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include" \
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --with-fs --with-loop --with-swap --with-part --with-mdraid --with-dm --with-crypto --with-nvme \
        --without-lvm --without-lvm_dbus \
        --without-nvdimm --without-mpath --without-btrfs \
        --without-escrow --without-smart --without-smartmontools \
        --without-tools --without-gtk-doc --without-python3 --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
