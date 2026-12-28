PKG_NAME="usb-modeswitch"
PKG_VER="2.6.2"
PKG_EXT="bz2"
PKG_URL="https://deb.debian.org/debian/pool/main/u/usb-modeswitch/usb-modeswitch_${PKG_VER}.orig.tar.bz2"
build() {
    export CFLAGS="$CFLAGS -Wall -Wno-deprecated-declarations -isystem $STAGE_DIR/usr/include"
    export LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib"
    make all-with-dynlink-dispatcher
    install -D --mode=755 usb_modeswitch "$DESTDIR/usr/sbin/usb_modeswitch"
    install -D --mode=755 usb_modeswitch_dispatcher "$DESTDIR/usr/sbin/usb_modeswitch_dispatcher"
    install -D --mode=755 usb_modeswitch.sh "$DESTDIR/usr/lib/udev/usb_modeswitch"
    install -D --mode=644 usb_modeswitch.conf "$DESTDIR/etc/usb_modeswitch.conf"
    install -D --mode=644 usb_modeswitch@.service "$DESTDIR/usr/lib/systemd/system/usb_modeswitch@.service"
}
