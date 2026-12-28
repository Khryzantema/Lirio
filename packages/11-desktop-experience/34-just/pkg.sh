PKG_NAME="just"
PKG_VER="1.60.0"
PKG_EXT="gz"
PKG_URL="https://github.com/casey/just/releases/download/${PKG_VER}/just-${PKG_VER}-x86_64-unknown-linux-musl.tar.gz"
build() {
    # Tarball do just não tem diretório raiz; extrai direto do $ARCHIVE
    tar -xzf "$ARCHIVE" -C . just completions/just.fish
    install -Dm755 just "$DESTDIR/usr/bin/just"
    install -Dm644 completions/just.fish "$DESTDIR/usr/share/fish/vendor_completions.d/just.fish"
}
