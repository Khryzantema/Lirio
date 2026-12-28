PKG_NAME="udisks"
PKG_VER="2.10.1"
PKG_EXT="bz2"
PKG_URL="https://github.com/storaged-project/udisks/releases/download/udisks-${PKG_VER}/udisks-${PKG_VER}.tar.bz2"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    export GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext"
    CPPFLAGS="-isystem $STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --localstatedir=/var \
        --disable-static --disable-man --disable-gtk-doc --disable-introspection \
        --disable-vdo --disable-lvm2 --disable-lvmcache --disable-btrfs \
        --disable-zram --disable-iscsi --disable-daemon-tests \
        --with-systemdsystemunitdir=/usr/lib/systemd/system \
        --with-udevdir=/usr/lib/udev
    make
    make DESTDIR="$DESTDIR" install
    rm -f "$DESTDIR"/usr/lib/*.la
}
