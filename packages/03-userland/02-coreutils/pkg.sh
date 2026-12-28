PKG_NAME="coreutils"
PKG_VER="9.5"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/coreutils/coreutils-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --enable-no-install-program=kill,uptime
    make
    make DESTDIR="$DESTDIR" install
}
