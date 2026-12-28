PKG_NAME="libxml2"
PKG_VER="2.13.5"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/libxml2/2.13/libxml2-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --disable-static --without-python --with-history=no
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
