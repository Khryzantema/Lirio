PKG_NAME="dosfstools"
PKG_VER="4.2"
PKG_EXT="gz"
PKG_URL="https://github.com/dosfstools/dosfstools/releases/download/v${PKG_VER}/dosfstools-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --enable-compat-symlinks
    make
    make DESTDIR="$DESTDIR" install
}
