PKG_NAME="libbytesize"
PKG_VER="2.11"
PKG_EXT="gz"
PKG_URL="https://github.com/storaged-project/libbytesize/releases/download/${PKG_VER}/libbytesize-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --without-python3 --without-tools --without-gtk-doc --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
