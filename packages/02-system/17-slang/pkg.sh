PKG_NAME="slang"
PKG_VER="2.3.3"
PKG_EXT="bz2"
PKG_URL="https://www.jedsoft.org/releases/slang/slang-${PKG_VER}.tar.bz2"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --with-readline=slang
    make -j1
    make -j1 DESTDIR="$DESTDIR" install-all
}
