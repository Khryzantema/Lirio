PKG_NAME="lua"
PKG_VER="5.4.7"
PKG_EXT="gz"
PKG_URL="https://www.lua.org/ftp/lua-${PKG_VER}.tar.gz"
build() {
    make MYCFLAGS="$CFLAGS -fPIC" MYLDFLAGS="-Wl,-E" linux
    make INSTALL_TOP="$DESTDIR/usr" INSTALL_LIB="$DESTDIR/usr/lib" install
    gcc -shared -Wl,-soname,liblua.so.5.4 -o "$DESTDIR/usr/lib/liblua.so.5.4.7" \
        $(for o in src/*.o; do case "$o" in src/lua.o|src/luac.o) ;; *) echo "$o" ;; esac; done) -lm -ldl
    ln -sf liblua.so.5.4.7 "$DESTDIR/usr/lib/liblua.so.5.4"
    ln -sf liblua.so.5.4.7 "$DESTDIR/usr/lib/liblua.so"
    mkdir -p "$DESTDIR/usr/lib/pkgconfig"
    cat > "$DESTDIR/usr/lib/pkgconfig/lua.pc" <<'EOF'
prefix=/usr
exec_prefix=${prefix}
libdir=/usr/lib
includedir=/usr/include

Name: Lua
Description: An Extensible Extension Language
Version: 5.4.7
Libs: -L${libdir} -llua -lm -ldl
Cflags: -I${includedir}
EOF
    ln -sf lua.pc "$DESTDIR/usr/lib/pkgconfig/lua5.4.pc"
    ln -sf lua.pc "$DESTDIR/usr/lib/pkgconfig/lua-5.4.pc"
}
