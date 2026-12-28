PKG_NAME="flatpak"
PKG_VER="1.16.6"
PKG_EXT="xz"
PKG_URL="https://github.com/flatpak/flatpak/releases/download/${PKG_VER}/flatpak-${PKG_VER}.tar.xz"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    export GETTEXTDATADIRS="$STAGE_DIR/usr/share/gettext:/usr/share/gettext"
    for tool in bwrap xdg-dbus-proxy fusermount3; do
        printf '#!/bin/sh\nexec %s/usr/lib/ld-linux-x86-64.so.2 --library-path %s/usr/lib %s/usr/bin/%s "$@"\n' \
            "$STAGE_DIR" "$STAGE_DIR" "$STAGE_DIR" "$tool" > "/usr/bin/$tool"
        chmod +x "/usr/bin/$tool"
    done
    cat > /tmp/lirio-gcr <<EOF
#!/bin/sh
exec $STAGE_DIR/usr/lib/ld-linux-x86-64.so.2 --library-path $STAGE_DIR/usr/lib $STAGE_DIR/usr/bin/glib-compile-resources "\$@"
EOF
    chmod +x /tmp/lirio-gcr
    cat > /tmp/lirio-native.ini <<EOF
[binaries]
glib-compile-resources = '/tmp/lirio-gcr'
EOF
    # Lírio Linux: lirio-hide oculta entradas POSIX da raiz no getdents64("/");
    # injeta essas entradas via fstatat() no wrapper bwrap do xdg-dbus-proxy
    python3 - << 'PYEOF'
p = "common/flatpak-run-dbus.c"
s = open(p).read()
needle = '  flatpak_bwrap_add_args (bwrap, "--bind", proxy_socket_dir, proxy_socket_dir, NULL);'
assert needle in s, "needle not found in flatpak-run-dbus.c"
patch = '''  {
    static const char *const lirio_hidden[] = {
      "bin", "sbin", "lib", "lib64", "usr", "etc", "var",
      "tmp", "run", "proc", "sys", "dev", NULL
    };
    for (int li = 0; lirio_hidden[li] != NULL; li++)
      {
        struct stat lst;
        if (fstatat (dir_iter.fd, lirio_hidden[li], &lst, AT_SYMLINK_NOFOLLOW) != 0)
          continue;
        if (S_ISDIR (lst.st_mode))
          {
            if (strcmp (lirio_hidden[li], "tmp") == 0 ||
                strcmp (lirio_hidden[li], "var") == 0 ||
                strcmp (lirio_hidden[li], "run") == 0)
              flatpak_bwrap_add_arg (bwrap, "--bind");
            else
              flatpak_bwrap_add_arg (bwrap, "--ro-bind");
            flatpak_bwrap_add_arg_printf (bwrap, "/%s", lirio_hidden[li]);
            flatpak_bwrap_add_arg_printf (bwrap, "/%s", lirio_hidden[li]);
          }
        else if (S_ISLNK (lst.st_mode))
          {
            g_autofree gchar *ltarget = glnx_readlinkat_malloc (dir_iter.fd, lirio_hidden[li], NULL, error);
            if (ltarget == NULL)
              return FALSE;
            flatpak_bwrap_add_args (bwrap, "--symlink", ltarget, NULL);
            flatpak_bwrap_add_arg_printf (bwrap, "/%s", lirio_hidden[li]);
          }
      }
  }

''' + needle
open(p, "w").write(s.replace(needle, patch, 1))
PYEOF
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --localstatedir=/var --buildtype=release --native-file /tmp/lirio-native.ini \
        -Dc_args="-isystem $STAGE_DIR/usr/include -isystem $STAGE_DIR/usr/include/libxml2" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsystem_bubblewrap=/usr/bin/bwrap \
        -Dsystem_dbus_proxy=/usr/bin/xdg-dbus-proxy \
        -Dhttp_backend=curl \
        -Dseccomp=enabled -Dsystem_helper=enabled \
        -Dselinux_module=disabled -Dmalcontent=disabled -Ddconf=disabled \
        -Dwayland_security_context=disabled \
        -Dman=disabled -Ddocbook_docs=disabled -Dgtkdoc=disabled \
        -Dgir=disabled -Dtests=false -Dinstalled_tests=false \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
    rm -f /usr/bin/bwrap /usr/bin/xdg-dbus-proxy /usr/bin/fusermount3 /tmp/lirio-gcr /tmp/lirio-native.ini
}
