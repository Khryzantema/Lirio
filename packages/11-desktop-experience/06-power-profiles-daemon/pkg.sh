PKG_NAME="power-profiles-daemon"
PKG_VER="0.30"
PKG_EXT="bz2"
PKG_URL="https://gitlab.freedesktop.org/upower/power-profiles-daemon/-/archive/${PKG_VER}/power-profiles-daemon-${PKG_VER}.tar.bz2"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    export GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext"
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --localstatedir=/var \
        --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dmanpage=disabled -Dgtk_doc=false -Dtests=false \
        -Dzshcomp=disabled -Dbashcomp=disabled \
        -Dsystemdsystemunitdir=/usr/lib/systemd/system \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
    if [ -d "$DESTDIR$STAGE_DIR/usr" ]; then
        mkdir -p "$DESTDIR/usr"
        cp -a "$DESTDIR$STAGE_DIR/usr/." "$DESTDIR/usr/"
        rm -rf "$DESTDIR/build"
    fi
}
