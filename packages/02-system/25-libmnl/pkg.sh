PKG_NAME="libmnl"
PKG_VER="1.0.5"
PKG_EXT="bz2"
PKG_URL="https://www.netfilter.org/projects/libmnl/files/libmnl-${PKG_VER}.tar.bz2"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
