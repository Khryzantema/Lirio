PKG_NAME="hicolor-icon-theme"
PKG_VER="0.18"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/h/hicolor-icon-theme/hicolor-icon-theme_0.18.orig.tar.xz"
build() {
    meson setup build --prefix=/usr --buildtype=release
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
