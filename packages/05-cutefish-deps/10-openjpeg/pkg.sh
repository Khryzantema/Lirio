PKG_NAME="openjpeg"
PKG_VER="2.5.3"
PKG_EXT="gz"
PKG_URL="https://github.com/uclouvain/openjpeg/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC_LIBS=OFF -DBUILD_CODEC=OFF -DBUILD_DOC=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
