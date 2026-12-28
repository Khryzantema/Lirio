PKG_NAME="less"
PKG_VER="668"
PKG_EXT="gz"
PKG_URL="https://greenwoodsoftware.com/less/less-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include -I$STAGE_DIR/usr/include/ncursesw" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --sysconfdir=/etc
    make
    make DESTDIR="$DESTDIR" install
}
