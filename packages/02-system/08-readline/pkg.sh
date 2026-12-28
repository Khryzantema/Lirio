PKG_NAME="readline"
PKG_VER="8.2.13"
PKG_EXT="gz"
PKG_URL="https://ftp.gnu.org/gnu/readline/readline-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include -I$STAGE_DIR/usr/include/ncursesw" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --with-curses
    make SHLIB_LIBS="-L$STAGE_DIR/usr/lib -lncursesw"
    make SHLIB_LIBS="-L$STAGE_DIR/usr/lib -lncursesw" DESTDIR="$DESTDIR" install
}
