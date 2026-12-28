PKG_NAME="gawk"
PKG_VER="5.3.1"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/gawk/gawk-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
