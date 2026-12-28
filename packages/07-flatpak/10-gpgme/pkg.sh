PKG_NAME="gpgme"
PKG_VER="1.24.1"
PKG_EXT="bz2"
PKG_URL="https://www.gnupg.org/ftp/gcrypt/gpgme/gpgme-${PKG_VER}.tar.bz2"
build() {
    GPGRT_CONFIG="$STAGE_DIR/usr/bin/gpgrt-config" \
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-gpg-test \
        --disable-gpgsm-test --enable-languages="" \
        --with-libgpg-error-prefix="$STAGE_DIR/usr" \
        --with-libassuan-prefix="$STAGE_DIR/usr"
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
