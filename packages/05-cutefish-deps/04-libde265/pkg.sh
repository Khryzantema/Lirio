PKG_NAME="libde265"
PKG_VER="1.0.15"
PKG_EXT="gz"
PKG_URL="https://github.com/strukturag/libde265/releases/download/v${PKG_VER}/libde265-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-dec265 --disable-sherlock265
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
