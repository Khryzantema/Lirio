PKG_NAME="popt"
PKG_VER="1.19"
PKG_EXT="gz"
PKG_URL="http://ftp.rpm.org/popt/releases/popt-1.x/popt-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
