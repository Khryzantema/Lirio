PKG_NAME="icu"
PKG_VER="76.1"
PKG_EXT="gz"
PKG_URL="https://github.com/unicode-org/icu/releases/download/release-76-1/icu4c-76_1-src.tgz"
build() {
    cd source
    ./configure --prefix=/usr --libdir=/usr/lib --disable-samples --disable-tests
    make
    make DESTDIR="$DESTDIR" install
}
