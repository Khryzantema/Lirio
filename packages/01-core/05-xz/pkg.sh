PKG_NAME="xz"
PKG_VER="5.8.5"
PKG_EXT="xz"
PKG_URL="https://github.com/tukaani-project/xz/releases/download/v${PKG_VER}/xz-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-doc --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
