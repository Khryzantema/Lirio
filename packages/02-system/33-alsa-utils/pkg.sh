PKG_NAME="alsa-utils"
PKG_VER="1.2.13"
PKG_EXT="bz2"
PKG_URL="https://www.alsa-project.org/files/pub/utils/alsa-utils-${PKG_VER}.tar.bz2"
build() {
    rm -f "$STAGE_DIR"/usr/lib/*.la
    CPPFLAGS="-I$STAGE_DIR/usr/include -I$STAGE_DIR/usr/include/ncursesw" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --disable-alsaconf --disable-bat --disable-xmlto --disable-rst2man \
        --disable-nls --with-curses=ncursesw
    make
    make DESTDIR="$DESTDIR" install
}
