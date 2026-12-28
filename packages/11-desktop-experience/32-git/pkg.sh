PKG_NAME="git"
PKG_VER="2.56.1"
PKG_EXT="xz"
PKG_URL="https://cdn.kernel.org/pub/software/scm/git/git-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    local make_opts=(
        prefix=/usr
        CC=gcc
        CFLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include"
        LDFLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib"
        CURLDIR="$STAGE_DIR/usr"
        CURL_LIBCURL="-L$STAGE_DIR/usr/lib -lcurl"
        OPENSSLDIR="$STAGE_DIR/usr"
        ZLIB_PATH="$STAGE_DIR/usr"
        NO_TCLTK=1 NO_GETTEXT=1 NO_PERL=1 NO_PYTHON=1 NO_EXPAT=1
    )
    make -j"$(nproc)" "${make_opts[@]}" all
    make "${make_opts[@]}" DESTDIR="$DESTDIR" install
}
