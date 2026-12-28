PKG_NAME="libzip"
PKG_VER="1.11.3"
PKG_EXT="xz"
PKG_URL="https://libzip.org/download/libzip-${PKG_VER}.tar.xz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_C_FLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TOOLS=OFF -DBUILD_REGRESS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_DOC=OFF \
        -DENABLE_GNUTLS=OFF -DENABLE_MBEDTLS=OFF -DENABLE_OPENSSL=ON
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
