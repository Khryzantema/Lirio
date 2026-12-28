PKG_NAME="sed"
PKG_VER="4.9"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/sed/sed-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
