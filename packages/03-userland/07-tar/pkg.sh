PKG_NAME="tar"
PKG_VER="1.35"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/tar/tar-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
