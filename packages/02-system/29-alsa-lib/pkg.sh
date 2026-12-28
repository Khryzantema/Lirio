PKG_NAME="alsa-lib"
PKG_VER="1.2.13"
PKG_EXT="bz2"
PKG_URL="https://www.alsa-project.org/files/pub/lib/alsa-lib-${PKG_VER}.tar.bz2"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static --disable-python
    make
    make DESTDIR="$DESTDIR" install
}
