PKG_NAME="libffi"
PKG_VER="3.4.6"
PKG_EXT="gz"
PKG_URL="https://github.com/libffi/libffi/releases/download/v${PKG_VER}/libffi-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --with-gcc-arch=x86-64-v2
    make
    make DESTDIR="$DESTDIR" install
}
