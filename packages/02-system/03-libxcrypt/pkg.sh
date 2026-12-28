PKG_NAME="libxcrypt"
PKG_VER="4.4.36"
PKG_EXT="xz"
PKG_URL="https://github.com/besser82/libxcrypt/releases/download/v${PKG_VER}/libxcrypt-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib \
        --enable-hashes=strong,glibc --enable-obsolete-api=no \
        --disable-static --disable-failure-tokens
    make
    make DESTDIR="$DESTDIR" install
}
