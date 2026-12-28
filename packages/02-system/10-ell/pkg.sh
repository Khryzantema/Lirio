PKG_NAME="ell"
PKG_VER="0.83"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/libs/ell/ell-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
