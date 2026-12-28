PKG_NAME="jimtcl"
PKG_VER="0.83"
PKG_EXT="gz"
PKG_URL="https://deb.debian.org/debian/pool/main/j/jimtcl/jimtcl_${PKG_VER}.orig.tar.gz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --shared
    make
    make DESTDIR="$DESTDIR" install
}
