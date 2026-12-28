PKG_NAME="ffmpeg"
PKG_VER="7.1.1"
PKG_EXT="xz"
PKG_URL="https://ffmpeg.org/releases/ffmpeg-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib \
        --extra-cflags="$CFLAGS -I$STAGE_DIR/usr/include" \
        --extra-ldflags="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        --enable-shared --disable-static --disable-debug \
        --disable-doc --disable-programs --disable-x86asm \
        --enable-vaapi
    make
    make DESTDIR="$DESTDIR" install
}
