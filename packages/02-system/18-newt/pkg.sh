PKG_NAME="newt"
PKG_VER="0.52.25"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/n/newt/newt_${PKG_VER}.orig.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --without-python --without-tcl --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
