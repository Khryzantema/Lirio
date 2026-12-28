PKG_NAME="json-c"
PKG_VER="0.18"
PKG_EXT="gz"
PKG_URL="https://s3.amazonaws.com/json-c_releases/releases/json-c-${PKG_VER}.tar.gz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC_LIBS=OFF -DBUILD_TESTING=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
