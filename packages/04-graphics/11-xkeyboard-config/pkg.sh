PKG_NAME="xkeyboard-config"
PKG_VER="2.43"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/data/xkeyboard-config/xkeyboard-config-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --buildtype=release \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
