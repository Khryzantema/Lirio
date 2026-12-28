PKG_NAME="bash"
PKG_VER="5.2.37"
PKG_EXT="gz"
PKG_URL="https://ftp.gnu.org/gnu/bash/bash-${PKG_VER}.tar.gz"
build() {
    CFLAGS="$CFLAGS -std=gnu17 -Wno-error=implicit-function-declaration" ./configure --prefix=/usr --without-bash-malloc
    make
    make DESTDIR="$DESTDIR" install
    ln -sf bash "$DESTDIR/usr/bin/sh"
}
