PKG_NAME="cutefish-wallpapers"
PKG_VER="bromelia"
PKG_LOCAL_SRC="bromelia/wallpapers"
build() {
    cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
