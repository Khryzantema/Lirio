PKG_NAME="elfutils"
PKG_VER="0.192"
PKG_EXT="bz2"
PKG_URL="https://sourceware.org/elfutils/ftp/${PKG_VER}/elfutils-${PKG_VER}.tar.bz2"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --disable-debuginfod --disable-libdebuginfod --disable-nls \
        --disable-symbol-versioning
    make -C lib
    make -C libelf
    make -C libelf DESTDIR="$DESTDIR" install
    install -Dm644 config/libelf.pc "$DESTDIR/usr/lib/pkgconfig/libelf.pc"
}
