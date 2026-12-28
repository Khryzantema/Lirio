PKG_NAME="zstd"
PKG_VER="1.6.0"
PKG_EXT="gz"
PKG_URL="https://github.com/facebook/zstd/releases/download/v${PKG_VER}/zstd-${PKG_VER}.tar.gz"
build() {
    make prefix=/usr
    make prefix=/usr DESTDIR="$DESTDIR" install
}
