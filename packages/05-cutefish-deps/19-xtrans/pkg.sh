PKG_NAME="xtrans"
PKG_VER="1.5.2"
PKG_EXT="xz"
PKG_URL="https://www.x.org/archive/individual/lib/xtrans-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-docs
    make
    make DESTDIR="$DESTDIR" install
}
