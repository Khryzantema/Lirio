PKG_NAME="shadow"
PKG_VER="4.20.5"
PKG_EXT="xz"
PKG_URL="https://github.com/shadow-maint/shadow/releases/download/${PKG_VER}/shadow-${PKG_VER}.tar.xz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --with-libpam --without-libbsd --without-selinux --without-audit \
        --without-nscd --disable-man --disable-nls --disable-static \
        --with-group-name-max-length=32
    make
    make DESTDIR="$DESTDIR" install
}
