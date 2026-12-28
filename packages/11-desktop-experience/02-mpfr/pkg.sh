PKG_NAME="mpfr"
PKG_VER="4.2.1"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/mpfr/mpfr-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static \
        --with-gmp-include="$STAGE_DIR/usr/include" \
        --with-gmp-lib="$STAGE_DIR/usr/lib"
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
