PKG_NAME="Vulkan-Loader"
PKG_VER="1.4.309"
PKG_EXT="gz"
PKG_URL="https://github.com/KhronosGroup/Vulkan-Loader/archive/refs/tags/v${PKG_VER}.tar.gz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_C_FLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_WSI_XCB_SUPPORT=OFF -DBUILD_WSI_XLIB_SUPPORT=OFF \
        -DBUILD_WSI_WAYLAND_SUPPORT=ON -DBUILD_TESTS=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
