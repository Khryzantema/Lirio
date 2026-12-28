PKG_NAME="wayland-protocols"
PKG_VER="1.49"
PKG_EXT="xz"
PKG_URL="https://gitlab.freedesktop.org/wayland/wayland-protocols/-/releases/${PKG_VER}/downloads/wayland-protocols-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --buildtype=release -Dtests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
