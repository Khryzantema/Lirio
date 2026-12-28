PKG_NAME="xcb-proto"
PKG_VER="1.17.0"
PKG_EXT="xz"
PKG_URL="https://xorg.freedesktop.org/archive/individual/proto/xcb-proto-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr
    make
    make DESTDIR="$DESTDIR" install
}
