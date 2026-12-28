PKG_NAME="libndp"
PKG_VER="1.9"
PKG_EXT="gz"
PKG_URL="http://libndp.org/files/libndp-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --localstatedir=/var --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
