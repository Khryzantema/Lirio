PKG_NAME="plymouth"
PKG_VER="24.004.60"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/p/plymouth/plymouth_${PKG_VER}.orig.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    printf '#!/bin/sh\necho "%s"\n' "$PKG_VER" > scripts/generate-version.sh
    chmod +x scripts/generate-version.sh
    GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext" \
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include -isystem $STAGE_DIR/usr/include/glib-2.0 -isystem $STAGE_DIR/usr/lib/glib-2.0/include -isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/libdrm" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dgtk=disabled -Ddocs=false -Ddrm=true -Dpango=disabled -Dfreetype=enabled \
        -Dsystemd-integration=true -Dtracing=false -Dupstart-monitoring=false \
        -Dbackground-color=0x000000 \
        -Dbackground-start-color-stop=0x000000 \
        -Dbackground-end-color-stop=0x000000 \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
    if [ -d "$DESTDIR$STAGE_DIR/usr/lib/systemd/system" ]; then
        mkdir -p "$DESTDIR/usr/lib/systemd/system"
        cp -a "$DESTDIR$STAGE_DIR/usr/lib/systemd/system/." "$DESTDIR/usr/lib/systemd/system/"
        rm -rf "$DESTDIR/build"
    fi
    rm -rf "$DESTDIR/usr/share/plymouth/themes/spinfinity" \
           "$DESTDIR/usr/share/plymouth/themes/solar" \
           "$DESTDIR/usr/share/plymouth/themes/glow" \
           "$DESTDIR/usr/share/plymouth/themes/fade-in" \
           "$DESTDIR/usr/share/plymouth/themes/spinner" \
           "$DESTDIR/usr/share/plymouth/themes/bgrt"
    printf '[Daemon]\nTheme=lirio\nShowDelay=0\nDeviceTimeout=15\n' > "$DESTDIR/usr/share/plymouth/plymouthd.defaults"
    ln -sfn lirio/lirio.plymouth "$DESTDIR/usr/share/plymouth/themes/default.plymouth"
}
