PKG_NAME="fish"
PKG_VER="4.0.2"
PKG_EXT="xz"
PKG_URL="https://github.com/fish-shell/fish-shell/releases/download/${PKG_VER}/fish-${PKG_VER}.tar.xz"
build() {
    cmake -B build -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release \
        -DWITH_DOCS=OFF -DWITH_GETTEXT=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
