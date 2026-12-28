PKG_NAME="libsndfile"
PKG_VER="1.2.2"
PKG_EXT="xz"
PKG_URL="https://github.com/libsndfile/libsndfile/releases/download/${PKG_VER}/libsndfile-${PKG_VER}.tar.xz"
build() {
    cmake -S . -B build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DBUILD_SHARED_LIBS=ON \
        -DBUILD_PROGRAMS=OFF \
        -DBUILD_EXAMPLES=OFF \
        -DBUILD_TESTING=OFF \
        -DENABLE_EXTERNAL_LIBS=OFF \
        -DENABLE_MPEG=OFF \
        -DINSTALL_MANPAGES=OFF
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
