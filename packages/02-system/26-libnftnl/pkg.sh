PKG_NAME="libnftnl"
PKG_VER="1.2.8"
PKG_EXT="xz"
PKG_URL="https://www.netfilter.org/projects/libnftnl/files/libnftnl-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
