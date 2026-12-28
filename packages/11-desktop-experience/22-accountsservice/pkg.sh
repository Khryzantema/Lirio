PKG_NAME="accountsservice"
PKG_VER="23.13.9"
PKG_EXT="xz"
PKG_URL="https://deb.debian.org/debian/pool/main/a/accountsservice/accountsservice_${PKG_VER}.orig.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    export GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext"
    printf '#!/bin/sh\necho %s\n' "$PKG_VER" > generate-version.sh
    chmod +x generate-version.sh
    # Fix libdir/localstatedir/systemdsystemunitdir for Lírio
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --localstatedir=/var --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include -Wno-implicit-function-declaration" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsystemdsystemunitdir=/usr/lib/systemd/system \
        -Dadmin_group=wheel \
        -Delogind=false \
        -Dintrospection=false \
        -Dvapi=false \
        -Dgtk_doc=false \
        -Ddocbook=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
