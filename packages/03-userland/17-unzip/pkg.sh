PKG_NAME="unzip"
PKG_VER="60"
PKG_EXT="gz"
PKG_URL="https://downloads.sourceforge.net/infozip/unzip${PKG_VER}.tar.gz"
build() {
    make -f unix/Makefile linux_noasm \
        LOCAL_UNZIP="$CFLAGS -std=gnu17 -Wno-error=implicit-function-declaration -Wno-error=implicit-int"
    make -f unix/Makefile prefix="$DESTDIR/usr" install
}
