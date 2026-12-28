PKG_NAME="kmod"
PKG_VER="34.4"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/utils/kernel/kmod/kmod-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --with-zstd --with-xz --with-zlib --disable-manpages
    make
    make DESTDIR="$DESTDIR" install
    mkdir -p "$DESTDIR/usr/sbin"
    for cmd in depmod insmod lsmod modinfo modprobe rmmod; do
        ln -sf ../bin/kmod "$DESTDIR/usr/sbin/$cmd"
    done
}
