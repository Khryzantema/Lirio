PKG_NAME="expat"
PKG_VER="2.11.0"
PKG_EXT="xz"
PKG_URL="https://github.com/libexpat/libexpat/releases/download/R_2_11_0/expat-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static \
        --without-docbook --without-examples --without-tests
    make
    make DESTDIR="$DESTDIR" install
}
