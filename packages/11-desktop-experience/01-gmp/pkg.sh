PKG_NAME="gmp"
PKG_VER="6.3.0"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/gmp/gmp-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --enable-cxx --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
