PKG_NAME="keyutils"
PKG_VER="1.6.3"
PKG_EXT="gz"
PKG_URL="https://deb.debian.org/debian/pool/main/k/keyutils/keyutils_${PKG_VER}.orig.tar.gz"
build() {
    make NO_ARLIB=1 LIBDIR=/usr/lib USRLIBDIR=/usr/lib BINDIR=/usr/bin SBINDIR=/usr/bin \
        CFLAGS="$CFLAGS -fPIC"
    make NO_ARLIB=1 DESTDIR="$DESTDIR" LIBDIR=/usr/lib USRLIBDIR=/usr/lib BINDIR=/usr/bin SBINDIR=/usr/bin install
    ln -sfn libkeyutils.so.1 "$DESTDIR/usr/lib/libkeyutils.so"
}
