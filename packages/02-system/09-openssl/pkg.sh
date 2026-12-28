PKG_NAME="openssl"
PKG_VER="3.5.10"
PKG_EXT="gz"
PKG_URL="https://github.com/openssl/openssl/releases/download/openssl-${PKG_VER}/openssl-${PKG_VER}.tar.gz"
build() {
    ./Configure linux-x86_64 \
        --prefix=/usr --openssldir=/etc/ssl --libdir=lib \
        shared zlib-dynamic \
        "-I$STAGE_DIR/usr/include" "-L$STAGE_DIR/usr/lib"
    make
    make DESTDIR="$DESTDIR" install_sw install_ssldirs
}
