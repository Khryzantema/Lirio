PKG_NAME="findutils"
PKG_VER="4.10.0"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/findutils/findutils-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --localstatedir=/var/lib/locate --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
