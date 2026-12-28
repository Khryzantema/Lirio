PKG_NAME="Vulkan-Headers"
PKG_VER="1.4.309"
PKG_EXT="gz"
PKG_URL="https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    DESTDIR="$DESTDIR" cmake --install build
}
