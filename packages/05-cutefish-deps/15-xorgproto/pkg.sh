PKG_NAME="xorgproto"
PKG_VER="2024.1"
PKG_EXT="xz"
PKG_URL="https://xorg.freedesktop.org/archive/individual/proto/xorgproto-${PKG_VER}.tar.xz"
build() {
    meson setup build --prefix=/usr --buildtype=release
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
