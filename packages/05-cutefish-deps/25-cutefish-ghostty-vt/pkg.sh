PKG_NAME="cutefish-ghostty-vt"
PKG_VER="1.0.1"
PKG_EXT="gz"
PKG_URL="https://release.files.ghostty.org/libghostty-vt/${PKG_VER}/libghostty-vt-${PKG_VER}.tar.gz"
build() {
    local ZIG_VER="0.17.1"
    local ZIG_TAR="$SRC_CACHE/zig-x86_64-linux-${ZIG_VER}.tar.xz"
    local DEPS_TAR="$SRC_CACHE/libghostty-vt-${PKG_VER}-deps.tar.gz"
    if [ ! -s "$ZIG_TAR" ]; then
        curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$ZIG_TAR.part" \
            "https://ziglang.org/download/${ZIG_VER}/zig-x86_64-linux-${ZIG_VER}.tar.xz"
        mv "$ZIG_TAR.part" "$ZIG_TAR"
    fi
    if [ ! -s "$DEPS_TAR" ]; then
        curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$DEPS_TAR.part" \
            "https://release.files.ghostty.org/libghostty-vt/${PKG_VER}/libghostty-vt-${PKG_VER}-deps.tar.gz"
        mv "$DEPS_TAR.part" "$DEPS_TAR"
    fi
    mkdir -p "$WORK_DIR/zig" "$WORK_DIR/zigdeps" "$WORK_DIR/zig-cache" "$WORK_DIR/tmp-inst"
    tar -xf "$ZIG_TAR" -C "$WORK_DIR/zig" --strip-components=1
    tar -xf "$DEPS_TAR" -C "$WORK_DIR/zigdeps" --strip-components=1
    export ZIG_GLOBAL_CACHE_DIR="$WORK_DIR/zig-cache"
    DESTDIR="$WORK_DIR/tmp-inst" "$WORK_DIR/zig/zig" build \
        --prefix /usr --system "$WORK_DIR/zigdeps" \
        -Dcpu=baseline -Doptimize=ReleaseFast
    install -d "$DESTDIR/usr/lib" "$DESTDIR/usr/include" "$DESTDIR/usr/lib/pkgconfig"
    install -m 644 "$WORK_DIR/tmp-inst/usr/lib/libghostty-vt.a" "$DESTDIR/usr/lib/"
    cp -a "$WORK_DIR/tmp-inst/usr/include/ghostty" "$DESTDIR/usr/include/"
    cat > "$DESTDIR/usr/lib/pkgconfig/cutefish-ghostty-vt.pc" <<EOF
prefix=/usr
libdir=/usr/lib
includedir=/usr/include

Name: cutefish-ghostty-vt
Description: libghostty-vt, static, for building Cutefish
URL: https://github.com/ghostty-org/ghostty
Version: ${PKG_VER}
Cflags: -I\${includedir} -DGHOSTTY_STATIC
Libs: -L\${libdir} -lghostty-vt -lm
EOF
}
