PKG_NAME="libxcvt"
PKG_VER="0.1.3"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/lib/libxcvt-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
