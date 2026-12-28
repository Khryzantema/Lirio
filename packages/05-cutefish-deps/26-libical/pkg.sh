PKG_NAME="libical"
PKG_VER="3.0.20"
PKG_EXT="gz"
PKG_URL="https://github.com/libical/libical/releases/download/v${PKG_VER}/libical-${PKG_VER}.tar.gz"
build() {
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_C_FLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include" \
        -DCMAKE_CXX_FLAGS="$CXXFLAGS -idirafter $STAGE_DIR/usr/include" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release \
        -DSHARED_ONLY=ON -DICAL_GLIB=OFF -DICAL_BUILD_DOCS=OFF -DENABLE_GTK_DOC=OFF \
        -DGOBJECT_INTROSPECTION=OFF -DICAL_GLIB_VAPI=OFF -DWITH_CXX_BINDINGS=OFF \
        -DBUILD_TESTING=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
