PKG_NAME="zlib"
PKG_VER="1.3.1"
PKG_EXT="gz"
PKG_URL="https://github.com/madler/zlib/releases/download/v${PKG_VER}/zlib-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr
    make
    make DESTDIR="$DESTDIR" install
}
