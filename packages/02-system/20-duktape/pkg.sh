PKG_NAME="duktape"
PKG_VER="2.7.0"
PKG_EXT="xz"
PKG_URL="https://duktape.org/duktape-${PKG_VER}.tar.xz"
build() {
    sed -i 's/-Os/-O2/' Makefile.sharedlibrary
    make -f Makefile.sharedlibrary INSTALL_PREFIX=/usr
    make -f Makefile.sharedlibrary INSTALL_PREFIX=/usr DESTDIR="$DESTDIR" install
}
