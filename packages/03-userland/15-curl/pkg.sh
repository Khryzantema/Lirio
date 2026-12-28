PKG_NAME="curl"
PKG_VER="8.24.0"
PKG_EXT="xz"
PKG_URL="https://curl.se/download/curl-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --with-openssl="$STAGE_DIR/usr" \
        --with-zlib="$STAGE_DIR/usr" \
        --with-zstd="$STAGE_DIR/usr" \
        --with-ca-bundle=/etc/ssl/certs/ca-certificates.crt \
        --without-libpsl --without-libidn2 --without-brotli \
        --disable-ldap --disable-ldaps --disable-manual --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
