PKG_NAME="npth"
PKG_VER="1.8"
PKG_EXT="bz2"
PKG_URL="https://www.gnupg.org/ftp/gcrypt/npth/npth-${PKG_VER}.tar.bz2"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
