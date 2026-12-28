PKG_NAME="usb-modeswitch-data"
PKG_VER="20251207"
PKG_EXT="bz2"
PKG_URL="https://deb.debian.org/debian/pool/main/u/usb-modeswitch-data/usb-modeswitch-data_${PKG_VER}.orig.tar.bz2"
build() {
    make DESTDIR="$DESTDIR" RULESDIR="$DESTDIR/usr/lib/udev/rules.d" files-install db-install
}
