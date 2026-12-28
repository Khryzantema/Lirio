PKG_NAME="bzip2"
PKG_VER="1.0.8"
PKG_EXT="gz"
PKG_URL="https://sourceware.org/pub/bzip2/bzip2-${PKG_VER}.tar.gz"
build() {
    make -f Makefile-libbz2_so CFLAGS="$CFLAGS -fPIC"
    mkdir -p "$DESTDIR/usr/lib" "$DESTDIR/usr/bin"
    cp -a libbz2.so* "$DESTDIR/usr/lib/"
    ln -sf libbz2.so.1.0.8 "$DESTDIR/usr/lib/libbz2.so"
    ln -sf libbz2.so.1.0.8 "$DESTDIR/usr/lib/libbz2.so.1"
    cp -f bzip2-shared "$DESTDIR/usr/bin/bzip2"
    make clean
    make CFLAGS="$CFLAGS" bzip2recover libbz2.a
    install -Dm755 bzip2recover "$DESTDIR/usr/bin/bzip2recover"
    install -Dm644 bzlib.h "$DESTDIR/usr/include/bzlib.h"
    for f in bunzip2 bzcat; do ln -sf bzip2 "$DESTDIR/usr/bin/$f"; done
}
