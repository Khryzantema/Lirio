PKG_NAME="htop"
PKG_VER="3.3.0"
PKG_EXT="xz"
PKG_URL="https://github.com/htop-dev/htop/releases/download/${PKG_VER}/htop-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include -I$STAGE_DIR/usr/include/ncursesw" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --enable-unicode --enable-capabilities
    make
    make DESTDIR="$DESTDIR" install
}
