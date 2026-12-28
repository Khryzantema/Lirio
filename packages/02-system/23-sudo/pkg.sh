PKG_NAME="sudo"
PKG_VER="1.9.16p2"
PKG_EXT="gz"
PKG_URL="https://www.sudo.ws/dist/sudo-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --libexecdir=/usr/lib --with-pam --without-sendmail \
        --with-env-editor --with-passprompt="[sudo] senha para %p: " \
        --with-secure-path="/System/bin:/System/sbin:/usr/bin:/usr/sbin" \
        --disable-nls
    make
    make DESTDIR="$DESTDIR" install
}
