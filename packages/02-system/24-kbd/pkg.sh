PKG_NAME="kbd"
PKG_VER="2.7.1"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/utils/kbd/kbd-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --disable-vlock --disable-nls --disable-tests
    make
    make DESTDIR="$DESTDIR" install
}
