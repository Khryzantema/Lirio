PKG_NAME="glibc"
PKG_VER="2.40"
PKG_EXT="xz"
PKG_URL="https://ftp.gnu.org/gnu/glibc/glibc-${PKG_VER}.tar.xz"
build() {
    mkdir -p build && cd build && echo "rootsbindir=/usr/sbin" > configparms
    ../configure --prefix=/usr --disable-werror --enable-kernel=5.15 libc_cv_slibdir=/usr/lib
    make
    make DESTDIR="$DESTDIR" install
}
