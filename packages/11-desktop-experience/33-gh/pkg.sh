PKG_NAME="gh"
PKG_VER="2.108.0"
PKG_EXT="gz"
PKG_URL="https://github.com/cli/cli/releases/download/v${PKG_VER}/gh_${PKG_VER}_linux_amd64.tar.gz"
build() {
    install -Dm755 bin/gh "$DESTDIR/usr/bin/gh"
}
