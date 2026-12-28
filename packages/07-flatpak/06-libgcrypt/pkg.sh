PKG_NAME="libgcrypt"
PKG_VER="1.11.0"
PKG_EXT="bz2"
PKG_URL="https://www.gnupg.org/ftp/gcrypt/libgcrypt/libgcrypt-${PKG_VER}.tar.bz2"
build() {
    GPGRT_CONFIG="$STAGE_DIR/usr/bin/gpgrt-config" \
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-doc \
        --with-libgpg-error-prefix="$STAGE_DIR/usr"
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
