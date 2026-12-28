PKG_NAME="linux-headers"
PKG_VER="7.3.7"
PKG_EXT="xz"
PKG_URL="https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-${PKG_VER}.tar.xz"
build() {
    make mrproper
    make headers
    find usr/include -type f ! -name '*.h' -delete
    mkdir -p "$DESTDIR/usr"
    cp -rv usr/include "$DESTDIR/usr/"
}
