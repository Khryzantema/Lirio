PKG_NAME="gzip"
PKG_VER="1.13"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/gzip/gzip-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr
    make
    make DESTDIR="$DESTDIR" install
}
