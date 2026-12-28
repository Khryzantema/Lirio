PKG_NAME="procps-ng"
PKG_VER="4.0.5"
PKG_EXT="xz"
PKG_URL="https://sourceforge.net/projects/procps-ng/files/Production/procps-ng-${PKG_VER}.tar.xz/download"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include -I$STAGE_DIR/usr/include/ncursesw" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --disable-static --disable-nls --with-systemd
    make
    make DESTDIR="$DESTDIR" install
}
