PKG_NAME="file"
PKG_VER="5.46"
PKG_EXT="gz"
PKG_URL="https://astron.com/pub/file/file-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
