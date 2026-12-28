PKG_NAME="gnupg"
PKG_VER="2.4.7"
PKG_EXT="bz2"
PKG_URL="https://www.gnupg.org/ftp/gcrypt/gnupg/gnupg-${PKG_VER}.tar.bz2"
build() {
    GPGRT_CONFIG="$STAGE_DIR/usr/bin/gpgrt-config" \
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc --localstatedir=/var \
        --disable-doc --disable-nls --disable-tests --disable-scdaemon --disable-ldap \
        --disable-ccid-driver --disable-dirmngr --disable-wks-tools \
        --with-libgpg-error-prefix="$STAGE_DIR/usr" \
        --with-libgcrypt-prefix="$STAGE_DIR/usr" \
        --with-libassuan-prefix="$STAGE_DIR/usr" \
        --with-ksba-prefix="$STAGE_DIR/usr" \
        --with-npth-prefix="$STAGE_DIR/usr"
    make
    make DESTDIR="$DESTDIR" install
}
