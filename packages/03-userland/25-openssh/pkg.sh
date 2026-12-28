PKG_NAME="openssh"
PKG_VER="9.9p2"
PKG_EXT="gz"
PKG_URL="https://cdn.openbsd.org/pub/OpenBSD/OpenSSH/portable/openssh-${PKG_VER}.tar.gz"
build() {
    CPPFLAGS="-I$STAGE_DIR/usr/include" \
    LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
    ./configure --prefix=/usr --sysconfdir=/etc/ssh --libexecdir=/usr/lib/ssh \
        --with-ssl-dir="$STAGE_DIR/usr" \
        --without-openssl-header-check \
        --with-zlib="$STAGE_DIR/usr" \
        --with-pam \
        --with-privsep-path=/var/empty \
        --with-privsep-user=sshd \
        --with-default-path="/System/bin:/System/sbin:/usr/bin:/usr/sbin"
    make
    make DESTDIR="$DESTDIR" install-nokeys
}
