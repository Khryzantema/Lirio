PKG_NAME="exfatprogs"
PKG_VER="1.2.8"
PKG_EXT="xz"
PKG_URL="https://github.com/exfatprogs/exfatprogs/releases/download/${PKG_VER}/exfatprogs-${PKG_VER}.tar.xz"
build() {
    ./configure --prefix=/usr --libdir=/usr/lib
    make
    make DESTDIR="$DESTDIR" install
}
