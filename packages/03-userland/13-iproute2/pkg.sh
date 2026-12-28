PKG_NAME="iproute2"
PKG_VER="7.3.0"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/utils/net/iproute2/iproute2-${PKG_VER}.tar.xz"
build() {
    make SUBDIRS="lib ip bridge misc genl" \
        PREFIX=/usr SBINDIR=/usr/sbin LIBDIR=/usr/lib NETNS_RUN_DIR=/run/netns \
        CCOPTS="$CFLAGS"
    make SUBDIRS="lib ip bridge misc genl" \
        DESTDIR="$DESTDIR" PREFIX=/usr SBINDIR=/usr/sbin LIBDIR=/usr/lib install
}
