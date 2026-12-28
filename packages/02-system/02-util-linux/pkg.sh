PKG_NAME="util-linux"
PKG_VER="2.41.6"
PKG_EXT="xz"
PKG_URL="https://www.kernel.org/pub/linux/utils/util-linux/v2.41/util-linux-${PKG_VER}.tar.xz"
build() {
    sed -i '1i #include <linux/openat2.h>' libmount/src/hook_idmap.c
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    ./configure --prefix=/usr --libdir=/usr/lib \
        --enable-libmount --enable-libblkid \
        --disable-chfn-chsh --disable-nologin --disable-su --disable-setpriv \
        --disable-runuser --disable-pylibmount --disable-static \
        --disable-schedutils --disable-liblastlog2 \
        --without-python --without-systemd --without-systemdsystemunitdir \
        --disable-makeinstall-chown --disable-asciidoc
    make
    make DESTDIR="$DESTDIR" install
}
