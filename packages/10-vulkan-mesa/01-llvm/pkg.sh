PKG_NAME="llvm-project"
PKG_VER="19.1.7"
PKG_EXT="xz"
PKG_URL="https://github.com/llvm/llvm-project/releases/download/llvmorg-${PKG_VER}/llvm-project-${PKG_VER}.src.tar.xz"
build() {
    cmake -S llvm -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_FLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include" \
        -DCMAKE_CXX_FLAGS="$CXXFLAGS -isystem $STAGE_DIR/usr/include" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DLLVM_USE_LINKER=mold \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DLLVM_TARGETS_TO_BUILD="X86;AMDGPU" \
        -DLLVM_BUILD_LLVM_DYLIB=ON \
        -DLLVM_LINK_LLVM_DYLIB=ON \
        -DLLVM_ENABLE_RTTI=ON \
        -DLLVM_ENABLE_FFI=ON \
        -DLLVM_ENABLE_ZLIB=ON \
        -DLLVM_ENABLE_ZSTD=ON \
        -DLLVM_ENABLE_LIBXML2=OFF \
        -DLLVM_ENABLE_TERMINFO=OFF \
        -DLLVM_ENABLE_BINDINGS=OFF \
        -DLLVM_INCLUDE_BENCHMARKS=OFF \
        -DLLVM_INCLUDE_TESTS=OFF \
        -DLLVM_INCLUDE_EXAMPLES=OFF \
        -DLLVM_INCLUDE_DOCS=OFF \
        -DLLVM_INSTALL_UTILS=OFF
    cmake --build build -j"$(nproc)" --target LLVM llvm-config llvm-headers
    DESTDIR="$DESTDIR" cmake --install build --component LLVM
    DESTDIR="$DESTDIR" cmake --install build --component llvm-config
    DESTDIR="$DESTDIR" cmake --install build --component llvm-headers
}
