PKG_NAME="brotli"
PKG_VER="1.1.0"
PKG_EXT="gz"
PKG_URL="https://github.com/google/brotli/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON -DBROTLI_DISABLE_TESTS=ON
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
