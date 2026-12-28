PKG_NAME="xkbcomp"
PKG_VER="1.4.7"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/app/xkbcomp-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib
    make
    make DESTDIR="$DESTDIR" install
}
