PKG_NAME="mtdev"
PKG_VER="1.1.7"
PKG_EXT="bz2"
PKG_URL="https://bitmath.org/code/mtdev/mtdev-${PKG_VER}.tar.bz2"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
