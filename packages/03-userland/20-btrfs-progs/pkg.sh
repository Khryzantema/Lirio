PKG_NAME="btrfs-progs"
PKG_VER="6.12"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/kernel/people/kdave/btrfs-progs/btrfs-progs-v${PKG_VER}.tar.xz"
build() {
    CFLAGS="$CFLAGS -I$STAGE_DIR/usr/include" \
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --disable-documentation --disable-python --disable-lzo --disable-convert
    make
    make DESTDIR="$DESTDIR" install
}
