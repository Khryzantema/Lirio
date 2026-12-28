PKG_NAME="gdk-pixbuf"
PKG_VER="2.42.12"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/gdk-pixbuf/2.42/gdk-pixbuf-${PKG_VER}.tar.xz"
build() {
    sed -i "/subdir('thumbnailer')/d" meson.build
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    cat > /tmp/lirio-gcr <<EOF
#!/bin/sh
exec $STAGE_DIR/usr/lib/ld-linux-x86-64.so.2 --library-path $STAGE_DIR/usr/lib $STAGE_DIR/usr/bin/glib-compile-resources "\$@"
EOF
    chmod +x /tmp/lirio-gcr
    cat > /tmp/lirio-native.ini <<EOF
[binaries]
glib-compile-resources = '/tmp/lirio-gcr'
EOF
    meson setup build --prefix=/usr --libdir=/usr/lib --buildtype=release \
        --native-file /tmp/lirio-native.ini \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dpng=enabled -Djpeg=enabled -Dtiff=disabled -Dothers=disabled \
        -Dbuiltin_loaders=all -Dgio_sniffing=false \
        -Dintrospection=disabled -Dman=false -Dgtk_doc=false \
        -Dtests=false -Dinstalled_tests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
    rm -f /tmp/lirio-gcr /tmp/lirio-native.ini
}
