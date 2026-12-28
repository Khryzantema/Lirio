PKG_NAME="e2fsprogs"
PKG_VER="1.47.2"
PKG_EXT="xz"
PKG_URL="https://mirrors.edge.kernel.org/pub/linux/kernel/people/tytso/e2fsprogs/v${PKG_VER}/e2fsprogs-${PKG_VER}.tar.xz"
build() {
    mkdir -p build && cd build
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ../configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --enable-elf-shlibs --disable-libblkid --disable-libuuid \
        --disable-uuidd --disable-fsck --disable-nls --disable-fuse2fs
    make
    make DESTDIR="$DESTDIR" install
    make DESTDIR="$DESTDIR" install-libs
}
