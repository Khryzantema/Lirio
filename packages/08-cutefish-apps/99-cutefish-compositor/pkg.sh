PKG_NAME="cutefish-compositor"
PKG_VER="bromelia"
PKG_LOCAL_SRC="bromelia/compositor"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    # PipeWire 1.6.12 spa/utils/json-core.h usa isnormal/isinf/signbit sem std:: (quebra em C++20 com <cmath>)
    if [ -f "$STAGE_DIR/usr/include/spa-0.2/spa/utils/json-core.h" ]; then
        sed -i -E 's/\b(isnormal|isinf|signbit)\(/__builtin_\1(/g' \
            "$STAGE_DIR/usr/include/spa-0.2/spa/utils/json-core.h"
    fi
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_C_FLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/harfbuzz -idirafter $STAGE_DIR/usr/include" \
        -DCMAKE_CXX_FLAGS="$CXXFLAGS -isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/harfbuzz -idirafter $STAGE_DIR/usr/include" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
