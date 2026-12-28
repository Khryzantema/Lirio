PKG_NAME="cutefish-framework"
PKG_VER="bromelia"
PKG_LOCAL_SRC="bromelia/framework"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    sed -i 's/curl --fail/curl --retry 5 --retry-delay 3 --fail/g' scripts/fetch-pdfium.sh
    ./scripts/fetch-pdfium.sh
    find third_party/pdfium -type f \( -name '*.h' -o -name '*.cpp' \) -exec sed -i \
        -e 's/\(^\|[^.:>a-zA-Z0-9_]\)isnan(/\1std::isnan(/g' \
        -e 's/\(^\|[^.:>a-zA-Z0-9_]\)isinf(/\1std::isinf(/g' \
        -e 's/\(^\|[^.:>a-zA-Z0-9_]\)isfinite(/\1std::isfinite(/g' \
        -e 's/\(^\|[^.:>a-zA-Z0-9_]\)signbit(/\1std::signbit(/g' {} +
    local INC="-isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/harfbuzz -isystem $STAGE_DIR/usr/include/openjpeg-2.5 -idirafter $STAGE_DIR/usr/include"
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_C_FLAGS="$CFLAGS $INC" \
        -DCMAKE_CXX_FLAGS="$CXXFLAGS $INC" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
