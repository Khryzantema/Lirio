PKG_NAME="grep"
PKG_VER="3.11"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/grep/grep-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
