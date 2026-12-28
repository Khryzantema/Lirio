PKG_NAME="wireplumber"
PKG_VER="0.5.21"
PKG_EXT="gz"
PKG_URL="https://gitlab.freedesktop.org/pipewire/wireplumber/-/archive/${PKG_VER}/wireplumber-${PKG_VER}.tar.gz"
build() {
    mkdir -p "$PWD/_bin"
    cat > "$PWD/_bin/glib-compile-resources" <<EOF
#!/bin/sh
exec "$STAGE_DIR/usr/lib/ld-linux-x86-64.so.2" --library-path "$STAGE_DIR/usr/lib" "$STAGE_DIR/usr/bin/glib-compile-resources" "\$@"
EOF
    chmod +x "$PWD/_bin/glib-compile-resources"
    cat > "$PWD/_native.ini" <<EOF
[binaries]
glib-compile-resources = '$PWD/_bin/glib-compile-resources'
EOF
    export PATH="$PWD/_bin:$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release --native-file "$PWD/_native.ini" \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsystem-lua=true -Dsystem-lua-version=5.4 \
        -Dsystemd=enabled -Dsystemd-user-service=true \
        -Dsystemd-system-service=false \
        -Delogind=disabled -Dintrospection=disabled \
        -Ddoc=disabled -Dtests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
