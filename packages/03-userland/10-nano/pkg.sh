PKG_NAME="nano"
PKG_VER="8.3"
PKG_EXT="xz"
PKG_URL="https://ftpmirror.gnu.org/gnu/nano/nano-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include -I$STAGE_DIR/usr/include/ncursesw" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --sysconfdir=/etc --enable-utf8 --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
