PKG_NAME="pcre2"
PKG_VER="10.50"
PKG_EXT="bz2"
PKG_URL="https://github.com/PCRE2Project/pcre2/releases/download/pcre2-${PKG_VER}/pcre2-${PKG_VER}.tar.bz2"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --enable-unicode --enable-jit --enable-pcre2-16 --enable-pcre2-32 \
        --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
