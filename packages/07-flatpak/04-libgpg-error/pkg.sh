PKG_NAME="libgpg-error"
PKG_VER="1.51"
PKG_EXT="bz2"
PKG_URL="https://www.gnupg.org/ftp/gcrypt/libgpg-error/libgpg-error-${PKG_VER}.tar.bz2"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-doc --disable-nls --disable-tests
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
