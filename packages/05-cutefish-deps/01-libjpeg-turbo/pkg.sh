PKG_NAME="libjpeg-turbo"
PKG_VER="3.1.0"
PKG_EXT="gz"
PKG_URL="https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/${PKG_VER}/libjpeg-turbo-${PKG_VER}.tar.gz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=Release -DENABLE_STATIC=OFF -DWITH_TURBOJPEG=ON \
        -DWITH_SIMD=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
