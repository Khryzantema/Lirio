PKG_NAME="sbc"
PKG_VER="2.0"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/bluetooth/sbc-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-tester
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
