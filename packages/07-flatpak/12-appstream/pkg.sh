PKG_NAME="AppStream"
PKG_VER="1.0.5"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/a/appstream/appstream_${PKG_VER}.orig.tar.xz"
build() {
    [ -f meson.build ] || cd */
    sed -i "/subdir.*docs/d; /subdir.*data/d" meson.build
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
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release --native-file /tmp/lirio-native.ini \
        -Dc_args="-isystem $STAGE_DIR/usr/include -isystem $STAGE_DIR/usr/include/libxml2" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dstemming=false -Dvapi=false -Dgir=false -Dapidocs=false \
        -Dinstall-docs=false -Dsystemd=false -Dcompose=false -Dqt=false \
        -Dapt-support=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
    rm -f /tmp/lirio-gcr /tmp/lirio-native.ini
}
