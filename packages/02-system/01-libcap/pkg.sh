PKG_NAME="libcap"
PKG_VER="2.78"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/libs/security/linux-privs/libcap2/libcap-${PKG_VER}.tar.xz"
build() {
    make prefix=/usr lib=lib RAISE_SETFCAP=no
    make prefix=/usr lib=lib RAISE_SETFCAP=no DESTDIR="$DESTDIR" install
}
