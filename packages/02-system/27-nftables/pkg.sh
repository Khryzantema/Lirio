PKG_NAME="nftables"
PKG_VER="1.1.1"
PKG_EXT="xz"
PKG_URL="https://www.netfilter.org/projects/nftables/files/nftables-${PKG_VER}.tar.xz"
build() {
    rm -f "$STAGE_DIR"/usr/lib/*.la
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --with-mini-gmp --with-cli=readline --disable-man-doc --disable-python --disable-static
    make
    make DESTDIR="$DESTDIR" install
}
