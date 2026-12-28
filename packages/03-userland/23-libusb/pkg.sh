PKG_NAME="libusb"
PKG_VER="1.0.27"
PKG_EXT="bz2"
PKG_URL="https://github.com/libusb/libusb/releases/download/v${PKG_VER}/libusb-${PKG_VER}.tar.bz2"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
