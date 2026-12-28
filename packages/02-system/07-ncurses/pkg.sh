PKG_NAME="ncurses"
PKG_VER="6.5"
PKG_EXT="gz"
PKG_URL="https://ftp.gnu.org/gnu/ncurses/ncurses-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib \
        --with-shared --without-debug --without-normal \
        --with-cxx-shared --enable-pc-files \
        --with-pkg-config-libdir=/usr/lib/pkgconfig \
        --enable-widec --without-ada --without-manpages --without-tests
    make
    make DESTDIR="$DESTDIR" install
    for lib in ncurses form panel menu tinfo; do
        printf 'INPUT(-l%sw)\n' "$lib" > "$DESTDIR/usr/lib/lib${lib}.so"
        ln -sf "${lib}w.pc" "$DESTDIR/usr/lib/pkgconfig/${lib}.pc" 2>/dev/null || true
    done
    printf 'INPUT(-lncursesw)\n' > "$DESTDIR/usr/lib/libcurses.so"
    printf 'INPUT(-lncursesw)\n' > "$DESTDIR/usr/lib/libtinfo.so"
    ln -sf ncursesw.pc "$DESTDIR/usr/lib/pkgconfig/tinfo.pc"
}
