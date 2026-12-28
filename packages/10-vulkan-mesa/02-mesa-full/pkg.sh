PKG_NAME="mesa"
PKG_VER="26.3.2"
PKG_EXT="xz"
PKG_URL="https://archive.mesa3d.org/mesa-${PKG_VER}.tar.xz"
build() {
    command -v glslangValidator >/dev/null 2>&1 || {
        apt-get update -qq && apt-get install -y -qq --no-install-recommends glslang-tools
    }
    [ -x /usr/local/bin/cbindgen ] || cargo install --locked --root /usr/local cbindgen
    # Pass 1: compila o gerador mesa_clc nativo do host (usando Clang/LLVM/libclc/SPIRV do Debian Trixie)
    # para que o build alvo do Mesa não precise compilar Clang + libclc inteiros do zero.
    (
        unset PKG_CONFIG_LIBDIR DESTDIR
        export PKG_CONFIG_PATH="/usr/lib/x86_64-linux-gnu/pkgconfig:/usr/share/pkgconfig"
        export PATH="/usr/lib/llvm-19/bin:/usr/bin:/bin"
        meson setup build-clc --prefix=/usr/local --buildtype=release \
            -Dplatforms= \
            -Dgallium-drivers= \
            -Dvulkan-drivers= \
            -Dglx=disabled -Degl=disabled -Dgles1=disabled -Dgles2=disabled \
            -Dopengl=false \
            -Dllvm=enabled -Dshared-llvm=enabled \
            -Dmesa-clc=enabled -Dinstall-mesa-clc=true \
            -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled \
            || { cat build-clc/meson-logs/meson-log.txt; exit 1; }
        ninja -C build-clc
        ninja -C build-clc install
    )

    # Pass 2: Mesa 26.3.1 completo para o Lírio (NVK + RADV + ANV + VirtIO + Lavapipe + Zink + Gallium)
    # Evita que Vulkan-Headers 1.4.309 no stage sombreie os headers Vulkan mais novos do próprio Mesa 26.3.1
    mv "$STAGE_DIR/usr/include/vulkan" "$STAGE_DIR/usr/include/.vulkan.bak" 2>/dev/null || true
    mv "$STAGE_DIR/usr/include/vk_video" "$STAGE_DIR/usr/include/.vk_video.bak" 2>/dev/null || true
    restore_vk_headers() {
        mv "$STAGE_DIR/usr/include/.vulkan.bak" "$STAGE_DIR/usr/include/vulkan" 2>/dev/null || true
        mv "$STAGE_DIR/usr/include/.vk_video.bak" "$STAGE_DIR/usr/include/vk_video" 2>/dev/null || true
    }
    trap restore_vk_headers EXIT
    cat > /usr/local/bin/llvm-config <<EOF
#!/bin/sh
exec "$STAGE_DIR/usr/lib/ld-linux-x86-64.so.2" --library-path "$STAGE_DIR/usr/lib:/usr/lib/x86_64-linux-gnu" "$STAGE_DIR/usr/bin/llvm-config" "\$@"
EOF
    chmod +x /usr/local/bin/llvm-config
    export PATH="/usr/local/bin:$STAGE_DIR/usr/bin:$PATH"
    export LIBCLANG_PATH="/usr/lib/llvm-19/lib"
    meson setup build --prefix=/usr --libdir=/usr/lib --sysconfdir=/etc \
        --buildtype=release \
        --wrap-mode=default \
        -Dc_args="-isystem $STAGE_DIR/usr/include" \
        -Dcpp_args="-isystem $STAGE_DIR/usr/include" \
        -Dc_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dcpp_link_args="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -Dplatforms=wayland \
        -Dgallium-drivers=radeonsi,iris,crocus,nouveau,zink,virgl,llvmpipe \
        -Dvulkan-drivers=nouveau,amd,intel,intel_hasvk,virtio,swrast \
        -Dintel-rt=disabled \
        -Dmesa-clc=system \
        -Degl=enabled -Dgbm=enabled -Dgles1=disabled -Dgles2=enabled \
        -Dglvnd=enabled \
        -Dglx=disabled \
        -Dllvm=enabled -Dshared-llvm=enabled \
        -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled \
        -Dvideo-codecs=all \
        || { cat build/meson-logs/meson-log.txt; return 1; }
    ninja -C build
    DESTDIR="$DESTDIR" ninja -C build install
}
