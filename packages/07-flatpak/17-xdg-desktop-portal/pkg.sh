PKG_NAME="xdg-desktop-portal"
PKG_VER="1.18.4"
PKG_EXT="xz"
PKG_URL="https://github.com/flatpak/xdg-desktop-portal/releases/download/${PKG_VER}/xdg-desktop-portal-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    export GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext"
    cat > /tmp/lirio-gcr <<EOF
#!/bin/sh
exec $STAGE_DIR/usr/lib/ld-linux-x86-64.so.2 --library-path $STAGE_DIR/usr/lib $STAGE_DIR/usr/bin/glib-compile-resources "\$@"
EOF
    chmod +x /tmp/lirio-gcr
    cat > /tmp/lirio-native.ini <<EOF
[binaries]
glib-compile-resources = '/tmp/lirio-gcr'
EOF
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release --native-file /tmp/lirio-native.ini \
        -Dc_args="-isystem $STAGE_DIR/usr/include -Wno-error=incompatible-pointer-types" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsystemd=enabled -Dflatpak-interfaces=enabled -Dsandboxed-image-validation=false \
        -Dgeoclue=disabled \
        -Ddocbook-docs=disabled -Dman-pages=disabled -Dinstalled-tests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
