PKG_NAME="pciutils"
PKG_VER="3.13.0"
PKG_EXT="gz"
PKG_URL="https://github.com/pciutils/pciutils/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    make PREFIX=/usr SHAREDIR=/usr/share/hwdata SHARED=yes ZLIB=no DNS=no \
        OPT="$CFLAGS -I$STAGE_DIR/usr/include" \
        LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib"
    make DESTDIR="$DESTDIR" PREFIX=/usr SHAREDIR=/usr/share/hwdata SHARED=yes ZLIB=no DNS=no install install-lib
}
