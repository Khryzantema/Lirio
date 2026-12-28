PKG_NAME="yaml"
PKG_VER="0.2.5"
PKG_EXT="gz"
PKG_URL="https://github.com/yaml/libyaml/releases/download/${PKG_VER}/yaml-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
