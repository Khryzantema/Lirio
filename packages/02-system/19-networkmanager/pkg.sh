PKG_NAME="NetworkManager"
PKG_VER="1.50.0"
PKG_EXT="xz"
PKG_URL="https://download.gnome.org/sources/NetworkManager/1.50/NetworkManager-${PKG_VER}.tar.xz"
build() {
    command -v xsltproc >/dev/null 2>&1 || {
        apt-get update -qq
        apt-get install -y -qq --no-install-recommends xsltproc
        rm -rf /var/lib/apt/lists/*
    }
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --localstatedir=/var --buildtype=release \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dsystemdsystemunitdir=/usr/lib/systemd/system \
        -Dudev_dir=/usr/lib/udev \
        -Ddbus_conf_dir=/usr/share/dbus-1/system.d \
        -Dsession_tracking=systemd \
        -Dlibaudit=no \
        -Dcrypto=null \
        -Diwd=true \
        -Dwifi=true \
        -Dwext=false \
        -Dnmtui=true \
        -Dnmcli=true \
        -Dppp=false \
        -Dmodem_manager=false \
        -Dovs=false \
        -Dteamdctl=false \
        -Dpolkit=false \
        -Dselinux=false \
        -Dconcheck=false \
        -Dintrospection=false \
        -Dvapi=false \
        -Ddocs=false \
        -Dtests=no \
        -Dqt=false \
        -Dnm_cloud_setup=false \
        -Dbluez5_dun=false \
        -Debpf=false \
        -Dlibpsl=false \
        -Dreadline=libreadline \
        -Dnft=/usr/sbin/nft \
        -Diptables=/usr/sbin/iptables \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
