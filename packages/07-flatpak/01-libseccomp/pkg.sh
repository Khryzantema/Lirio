PKG_NAME="libseccomp"
PKG_VER="2.5.5"
PKG_EXT="gz"
PKG_URL="https://github.com/seccomp/libseccomp/releases/download/v${PKG_VER}/libseccomp-${PKG_VER}.tar.gz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib --disable-static
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
