PKG_NAME="libwebp"
PKG_VER="1.5.0"
PKG_EXT="gz"
PKG_URL="https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static \
        --enable-libwebpmux --enable-libwebpdemux --enable-libwebpdecoder --enable-libwebpextras
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
