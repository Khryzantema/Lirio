# --- STAGE 1: Ambiente base de compilação (base Debian pinada + ccache 12G + apt cache) ---
ARG LIRIO_VERSION=1.0.1
ARG NVIDIA_VER=620.85.02
ARG HELIUM_VER=0.23.4.1
ARG FIRMWARE_VER=20261124
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979 AS builder
RUN rm -f /etc/apt/apt.conf.d/docker-clean \
    && printf 'Binary::apt::APT::Keep-Downloaded-Packages "true";\n' > /etc/apt/apt.conf.d/keep-cache
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
    build-essential bc bison flex gawk python3 texinfo pkg-config \
    libssl-dev libelf-dev curl xz-utils zstd cpio gzip ca-certificates \
    openssl erofs-utils ccache
ENV PATH=/usr/lib/ccache:$PATH \
    CCACHE_DIR=/root/.cache/ccache \
    CCACHE_MAXSIZE=12G \
    CCACHE_COMPRESS=1 \
    CCACHE_COMPRESSLEVEL=1 \
    CCACHE_NOHASHDIR=1 \
    CCACHE_BASEDIR=/tmp/lirio-work \
    CCACHE_SLOPPINESS=time_macros,file_macro \
    XZ_OPT=-T0

# --- STAGE 1B: Toolchain completa compartilhada por todos os stages de pacotes ---
FROM builder AS pkg-builder
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
    meson ninja-build python3-jinja2 python3-packaging python3-mako python3-yaml python3-ply \
    python3-pyparsing python3-shtab python3-gi \
    gettext gperf cmake cargo rustc git clang mold itstool xsltproc
WORKDIR /build
COPY scripts/lirio-pkg.sh ./scripts/

# --- STAGE 2: Kernel Linux 7.3.7 (x86-64-v2 + lirio-hide, compilado 100% em RAM tmpfs) ---
FROM builder AS kernel
ARG KERNEL_VER=7.3.7
ARG NVIDIA_VER
ARG OGKM_COMMIT=c507de9952313bd4a9220337251f4d6b431beb0b
WORKDIR /build
COPY kernel/distro.fragment .
COPY kernel/apply-lirio-hide.pl .
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update -qq && apt-get install -y -qq --no-install-recommends pahole patch
RUN --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    f="/cache/linux-headers-${KERNEL_VER}.tar.xz"; \
    ( flock 9; \
      if [ ! -s "$f" ] || ! xz -t "$f" 2>/dev/null; then \
          rm -f "$f"; \
          tmp="$(mktemp "$f.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-${KERNEL_VER}.tar.xz" \
          && mv "$tmp" "$f"; \
      fi ) 9>"$f.lock"; \
    mkdir -p /tmp/linux; \
    tar -xJf "$f" -C /tmp/linux --strip-components=1; \
    cd /tmp/linux; \
    cp /build/distro.fragment /build/apply-lirio-hide.pl .; \
    p="/cache/0001-linux7.3-rc2-bore-7.0.4.patch"; \
    ( flock 9; \
      if [ ! -s "$p" ]; then \
          tmp="$(mktemp "$p.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://raw.githubusercontent.com/firelzrd/bore-scheduler/19cfa07068e359e7c0b00fd12b1738f1416a0e5d/patches/stable/0001-linux7.3-rc2-bore-7.0.4.patch" \
          && mv "$tmp" "$p"; \
      fi ) 9>"$p.lock"; \
    patch -p1 < "$p"; \
    perl apply-lirio-hide.pl; \
    make defconfig; \
    ./scripts/kconfig/merge_config.sh -m .config distro.fragment; \
    make olddefconfig; \
    grep -E "CONFIG_SCHED_BORE=|CONFIG_SCHED_CLASS_EXT=|CONFIG_DEBUG_INFO_BTF=" .config; \
    make -j"$(nproc)" KCFLAGS="-march=x86-64-v2" bzImage modules; \
    make INSTALL_MOD_PATH=/kmods INSTALL_MOD_STRIP=1 modules_install; \
    nv="/cache/open-gpu-kernel-modules-${NVIDIA_VER}.tar.gz"; \
    ( flock 9; \
      if [ ! -s "$nv" ]; then \
          tmp="$(mktemp "$nv.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/NVIDIA/open-gpu-kernel-modules/archive/refs/tags/${NVIDIA_VER}.tar.gz" \
          && mv "$tmp" "$nv"; \
      fi ) 9>"$nv.lock"; \
    KVER=$(basename /kmods/lib/modules/*); \
    mkdir -p /tmp/nvidia-open /tmp/ogkm "/kmods/lib/modules/${KVER}/extra/nvidia"; \
    tar -xzf "$nv" -C /tmp/nvidia-open --strip-components=1; \
    ogkm="/cache/ogkm-experimental-${OGKM_COMMIT}.tar.gz"; \
    ( flock 9; \
      if [ ! -s "$ogkm" ]; then \
          tmp="$(mktemp "$ogkm.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/kakra/ogkm-experimental/archive/${OGKM_COMMIT}.tar.gz" \
          && mv "$tmp" "$ogkm"; \
      fi ) 9>"$ogkm.lock"; \
    tar -xzf "$ogkm" -C /tmp/ogkm --strip-components=1 --wildcards "*/patches/${NVIDIA_VER}"; \
    pcount=0; \
    while IFS= read -r pfile; do \
        [ -n "$pfile" ] || continue; \
        case "$pfile" in \#*) continue ;; esac; \
        patch -p1 -s -d /tmp/nvidia-open < "/tmp/ogkm/patches/${NVIDIA_VER}/${pfile}"; \
        pcount=$((pcount + 1)); \
    done < "/tmp/ogkm/patches/${NVIDIA_VER}/series"; \
    echo ">>> ogkm-experimental (${OGKM_COMMIT}): ${pcount} patches aplicados em nvidia-open ${NVIDIA_VER}"; \
    rm -rf /tmp/ogkm; \
    make -C /tmp/nvidia-open -j"$(nproc)" modules SYSSRC=/tmp/linux SYSOUT=/tmp/linux IGNORE_CC_MISMATCH=1 CC=/usr/bin/gcc; \
    for ko in /tmp/nvidia-open/kernel-open/*.ko; do \
        strip --strip-debug "$ko" && install -m644 "$ko" "/kmods/lib/modules/${KVER}/extra/nvidia/"; \
    done; \
    rm -f /kmods/lib/modules/*/build /kmods/lib/modules/*/source; \
    cp arch/x86/boot/bzImage /bzImage

# --- STAGE 3: BusyBox estático para o initramfs (compilado em RAM tmpfs) ---
FROM builder AS busybox
ARG BUSYBOX_VER=1.37.0
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    f="/cache/busybox-${BUSYBOX_VER}.tar.bz2"; \
    ( flock 9; \
      if [ ! -s "$f" ]; then \
          tmp="$(mktemp "$f.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://busybox.net/downloads/busybox-${BUSYBOX_VER}.tar.bz2" \
          && mv "$tmp" "$f"; \
      fi ) 9>"$f.lock"; \
    mkdir -p /tmp/busybox; \
    tar -xjf "$f" -C /tmp/busybox --strip-components=1; \
    cd /tmp/busybox; \
    make defconfig; \
    sed -i 's/# CONFIG_STATIC is not set/CONFIG_STATIC=y/' .config; \
    sed -i 's/CONFIG_TC=y/# CONFIG_TC is not set/' .config; \
    make -j"$(nproc)" CFLAGS="-march=x86-64-v2 -O2"; \
    make CONFIG_PREFIX=/out install

# --- STAGE 4: Early CPU microcode Intel/AMD (em RAM tmpfs) ---
FROM builder AS initramfs-ucode
ARG INTEL_UCODE_TAG=microcode-20261110
ARG FIRMWARE_VER
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    iu="/cache/intel-${INTEL_UCODE_TAG}.tar.gz"; \
    ( flock 9; \
      if [ ! -s "$iu" ]; then \
          tmp="$(mktemp "$iu.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/intel/Intel-Linux-Processor-Microcode-Data-Files/archive/refs/tags/${INTEL_UCODE_TAG}.tar.gz" \
          && mv "$tmp" "$iu"; \
      fi ) 9>"$iu.lock"; \
    fw="/cache/linux-firmware-${FIRMWARE_VER}.tar.xz"; \
    ( flock 9; \
      if [ ! -s "$fw" ] || ! xz -t "$fw" 2>/dev/null; then \
          rm -f "$fw"; \
          tmp="$(mktemp "$fw.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://cdn.kernel.org/pub/linux/kernel/firmware/linux-firmware-${FIRMWARE_VER}.tar.xz" \
          && mv "$tmp" "$fw"; \
      fi ) 9>"$fw.lock"; \
    mkdir -p /tmp/ucode-work/intel /tmp/ucode-work/amd /tmp/ucode-cpio/kernel/x86/microcode; \
    tar -xzf "$iu" -C /tmp/ucode-work/intel --strip-components=1; \
    cat /tmp/ucode-work/intel/intel-ucode/* > /tmp/ucode-cpio/kernel/x86/microcode/GenuineIntel.bin; \
    tar -xJf "$fw" -C /tmp/ucode-work/amd --strip-components=1 --wildcards '*/amd-ucode/*.bin'; \
    cat /tmp/ucode-work/amd/amd-ucode/*.bin > /tmp/ucode-cpio/kernel/x86/microcode/AuthenticAMD.bin; \
    (cd /tmp/ucode-cpio && find . -print0 | cpio --null -ov --format=newc > /ucode.cpio)

# --- STAGE 5A: Camadas 01-core e 02-system (um layer por pacote, gerado por scripts/gen-containerfile.sh) ---
FROM pkg-builder AS stage-system

COPY packages/01-core/01-linux-headers/ ./packages/01-core/01-linux-headers/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/01-core/01-linux-headers/pkg.sh
COPY packages/01-core/02-zlib/ ./packages/01-core/02-zlib/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/01-core/02-zlib/pkg.sh
COPY packages/01-core/03-zstd/ ./packages/01-core/03-zstd/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/01-core/03-zstd/pkg.sh
COPY packages/01-core/04-glibc/ ./packages/01-core/04-glibc/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/01-core/04-glibc/pkg.sh
COPY packages/01-core/05-xz/ ./packages/01-core/05-xz/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/01-core/05-xz/pkg.sh
COPY packages/02-system/01-libcap/ ./packages/02-system/01-libcap/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/01-libcap/pkg.sh
COPY packages/02-system/02-util-linux/ ./packages/02-system/02-util-linux/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/02-util-linux/pkg.sh
COPY packages/02-system/03-libxcrypt/ ./packages/02-system/03-libxcrypt/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/03-libxcrypt/pkg.sh
COPY packages/02-system/03a-kmod/ ./packages/02-system/03a-kmod/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/03a-kmod/pkg.sh
COPY packages/02-system/03b-linux-pam/ ./packages/02-system/03b-linux-pam/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/03b-linux-pam/pkg.sh
COPY packages/02-system/04-systemd/ ./packages/02-system/04-systemd/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/04-systemd/pkg.sh
COPY packages/02-system/05-expat/ ./packages/02-system/05-expat/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/05-expat/pkg.sh
COPY packages/02-system/06-dbus/ ./packages/02-system/06-dbus/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/06-dbus/pkg.sh
COPY packages/02-system/07-ncurses/ ./packages/02-system/07-ncurses/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/07-ncurses/pkg.sh
COPY packages/02-system/08-readline/ ./packages/02-system/08-readline/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/08-readline/pkg.sh
COPY packages/02-system/09-openssl/ ./packages/02-system/09-openssl/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/09-openssl/pkg.sh
COPY packages/02-system/10-ell/ ./packages/02-system/10-ell/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/10-ell/pkg.sh
COPY packages/02-system/11-iwd/ ./packages/02-system/11-iwd/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/11-iwd/pkg.sh
COPY packages/02-system/12-libffi/ ./packages/02-system/12-libffi/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/12-libffi/pkg.sh
COPY packages/02-system/13-pcre2/ ./packages/02-system/13-pcre2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/13-pcre2/pkg.sh
COPY packages/02-system/14-glib/ ./packages/02-system/14-glib/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/14-glib/pkg.sh
COPY packages/02-system/15-libndp/ ./packages/02-system/15-libndp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/15-libndp/pkg.sh
COPY packages/02-system/16-popt/ ./packages/02-system/16-popt/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/16-popt/pkg.sh
COPY packages/02-system/17-slang/ ./packages/02-system/17-slang/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/17-slang/pkg.sh
COPY packages/02-system/18-newt/ ./packages/02-system/18-newt/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/18-newt/pkg.sh
COPY packages/02-system/19-networkmanager/ ./packages/02-system/19-networkmanager/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/19-networkmanager/pkg.sh
COPY packages/02-system/20-duktape/ ./packages/02-system/20-duktape/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/20-duktape/pkg.sh
COPY packages/02-system/21-polkit/ ./packages/02-system/21-polkit/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/21-polkit/pkg.sh
COPY packages/02-system/22-shadow/ ./packages/02-system/22-shadow/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/22-shadow/pkg.sh
COPY packages/02-system/23-sudo/ ./packages/02-system/23-sudo/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/23-sudo/pkg.sh
COPY packages/02-system/24-kbd/ ./packages/02-system/24-kbd/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/24-kbd/pkg.sh
COPY packages/02-system/25-libmnl/ ./packages/02-system/25-libmnl/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/25-libmnl/pkg.sh
COPY packages/02-system/26-libnftnl/ ./packages/02-system/26-libnftnl/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/26-libnftnl/pkg.sh
COPY packages/02-system/27-nftables/ ./packages/02-system/27-nftables/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/27-nftables/pkg.sh
COPY packages/02-system/28-zram-generator/ ./packages/02-system/28-zram-generator/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/28-zram-generator/pkg.sh
COPY packages/02-system/29-alsa-lib/ ./packages/02-system/29-alsa-lib/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/29-alsa-lib/pkg.sh
COPY packages/02-system/30-lua/ ./packages/02-system/30-lua/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/30-lua/pkg.sh
COPY packages/02-system/31-pipewire/ ./packages/02-system/31-pipewire/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/31-pipewire/pkg.sh
COPY packages/02-system/32-wireplumber/ ./packages/02-system/32-wireplumber/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/32-wireplumber/pkg.sh
COPY packages/02-system/33-alsa-utils/ ./packages/02-system/33-alsa-utils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/02-system/33-alsa-utils/pkg.sh

# --- STAGE 5B: Camada 03-userland (estágio separado evita limite de 127 layers do OverlayFS) ---
FROM pkg-builder AS stage-userland
COPY --from=stage-system /build/out ./out

COPY packages/03-userland/01-bash/ ./packages/03-userland/01-bash/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/01-bash/pkg.sh
COPY packages/03-userland/02-coreutils/ ./packages/03-userland/02-coreutils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/02-coreutils/pkg.sh
COPY packages/03-userland/03-fish/ ./packages/03-userland/03-fish/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/03-fish/pkg.sh
COPY packages/03-userland/04-grep/ ./packages/03-userland/04-grep/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/04-grep/pkg.sh
COPY packages/03-userland/05-sed/ ./packages/03-userland/05-sed/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/05-sed/pkg.sh
COPY packages/03-userland/06-findutils/ ./packages/03-userland/06-findutils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/06-findutils/pkg.sh
COPY packages/03-userland/07-tar/ ./packages/03-userland/07-tar/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/07-tar/pkg.sh
COPY packages/03-userland/08-gzip/ ./packages/03-userland/08-gzip/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/08-gzip/pkg.sh
COPY packages/03-userland/09-less/ ./packages/03-userland/09-less/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/09-less/pkg.sh
COPY packages/03-userland/10-nano/ ./packages/03-userland/10-nano/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/10-nano/pkg.sh
COPY packages/03-userland/11-procps-ng/ ./packages/03-userland/11-procps-ng/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/11-procps-ng/pkg.sh
COPY packages/03-userland/12-htop/ ./packages/03-userland/12-htop/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/12-htop/pkg.sh
COPY packages/03-userland/13-iproute2/ ./packages/03-userland/13-iproute2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/13-iproute2/pkg.sh
COPY packages/03-userland/14-iputils/ ./packages/03-userland/14-iputils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/14-iputils/pkg.sh
COPY packages/03-userland/15-curl/ ./packages/03-userland/15-curl/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/15-curl/pkg.sh
COPY packages/03-userland/16-bzip2/ ./packages/03-userland/16-bzip2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/16-bzip2/pkg.sh
COPY packages/03-userland/17-unzip/ ./packages/03-userland/17-unzip/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/17-unzip/pkg.sh
COPY packages/03-userland/18-file/ ./packages/03-userland/18-file/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/18-file/pkg.sh
COPY packages/03-userland/19-gawk/ ./packages/03-userland/19-gawk/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/19-gawk/pkg.sh
COPY packages/03-userland/20-btrfs-progs/ ./packages/03-userland/20-btrfs-progs/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/20-btrfs-progs/pkg.sh
COPY packages/03-userland/21-dosfstools/ ./packages/03-userland/21-dosfstools/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/21-dosfstools/pkg.sh
COPY packages/03-userland/22-pciutils/ ./packages/03-userland/22-pciutils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/22-pciutils/pkg.sh
COPY packages/03-userland/23-libusb/ ./packages/03-userland/23-libusb/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/23-libusb/pkg.sh
COPY packages/03-userland/24-usbutils/ ./packages/03-userland/24-usbutils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/24-usbutils/pkg.sh
COPY packages/03-userland/25-openssh/ ./packages/03-userland/25-openssh/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/03-userland/25-openssh/pkg.sh

# --- STAGE 5C: Camada 04-graphics (Wayland + Mesa + fontes) ---
FROM pkg-builder AS stage-graphics
COPY --from=stage-userland /build/out ./out

COPY packages/04-graphics/01-libxml2/ ./packages/04-graphics/01-libxml2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/01-libxml2/pkg.sh
COPY packages/04-graphics/02-libpng/ ./packages/04-graphics/02-libpng/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/02-libpng/pkg.sh
COPY packages/04-graphics/03-freetype/ ./packages/04-graphics/03-freetype/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/03-freetype/pkg.sh
COPY packages/04-graphics/04-fontconfig/ ./packages/04-graphics/04-fontconfig/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/04-fontconfig/pkg.sh
COPY packages/04-graphics/05-icu/ ./packages/04-graphics/05-icu/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/05-icu/pkg.sh
COPY packages/04-graphics/06-harfbuzz/ ./packages/04-graphics/06-harfbuzz/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/06-harfbuzz/pkg.sh
COPY packages/04-graphics/07-libpciaccess/ ./packages/04-graphics/07-libpciaccess/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/07-libpciaccess/pkg.sh
COPY packages/04-graphics/08-libdrm/ ./packages/04-graphics/08-libdrm/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/08-libdrm/pkg.sh
COPY packages/04-graphics/09-wayland/ ./packages/04-graphics/09-wayland/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/09-wayland/pkg.sh
COPY packages/04-graphics/10-wayland-protocols/ ./packages/04-graphics/10-wayland-protocols/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/10-wayland-protocols/pkg.sh
COPY packages/04-graphics/11-xkeyboard-config/ ./packages/04-graphics/11-xkeyboard-config/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/11-xkeyboard-config/pkg.sh
COPY packages/04-graphics/12-libxkbcommon/ ./packages/04-graphics/12-libxkbcommon/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/12-libxkbcommon/pkg.sh
COPY packages/04-graphics/13-libevdev/ ./packages/04-graphics/13-libevdev/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/13-libevdev/pkg.sh
COPY packages/04-graphics/14-mtdev/ ./packages/04-graphics/14-mtdev/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/14-mtdev/pkg.sh
COPY packages/04-graphics/15-libinput/ ./packages/04-graphics/15-libinput/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/15-libinput/pkg.sh
COPY packages/04-graphics/16-pixman/ ./packages/04-graphics/16-pixman/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/16-pixman/pkg.sh
COPY packages/04-graphics/17-mesa/ ./packages/04-graphics/17-mesa/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/04-graphics/17-mesa/pkg.sh

# --- STAGE 5D: Camada 05-cutefish-deps (codecs + X11/xcb + seatd + fuse3 + libs C++) ---
FROM pkg-builder AS stage-cutefish-deps
COPY --from=stage-graphics /build/out ./out

COPY packages/05-cutefish-deps/01-libjpeg-turbo/ ./packages/05-cutefish-deps/01-libjpeg-turbo/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/01-libjpeg-turbo/pkg.sh
COPY packages/05-cutefish-deps/02-libwebp/ ./packages/05-cutefish-deps/02-libwebp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/02-libwebp/pkg.sh
COPY packages/05-cutefish-deps/03-libtiff/ ./packages/05-cutefish-deps/03-libtiff/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/03-libtiff/pkg.sh
COPY packages/05-cutefish-deps/04-libde265/ ./packages/05-cutefish-deps/04-libde265/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/04-libde265/pkg.sh
COPY packages/05-cutefish-deps/05-libheif/ ./packages/05-cutefish-deps/05-libheif/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/05-libheif/pkg.sh
COPY packages/05-cutefish-deps/06-brotli/ ./packages/05-cutefish-deps/06-brotli/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/06-brotli/pkg.sh
COPY packages/05-cutefish-deps/07-highway/ ./packages/05-cutefish-deps/07-highway/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/07-highway/pkg.sh
COPY packages/05-cutefish-deps/08-lcms2/ ./packages/05-cutefish-deps/08-lcms2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/08-lcms2/pkg.sh
COPY packages/05-cutefish-deps/09-libjxl/ ./packages/05-cutefish-deps/09-libjxl/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/09-libjxl/pkg.sh
COPY packages/05-cutefish-deps/10-openjpeg/ ./packages/05-cutefish-deps/10-openjpeg/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/10-openjpeg/pkg.sh
COPY packages/05-cutefish-deps/11-abseil-cpp/ ./packages/05-cutefish-deps/11-abseil-cpp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/11-abseil-cpp/pkg.sh
COPY packages/05-cutefish-deps/12-libva/ ./packages/05-cutefish-deps/12-libva/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/12-libva/pkg.sh
COPY packages/05-cutefish-deps/13-ffmpeg/ ./packages/05-cutefish-deps/13-ffmpeg/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/13-ffmpeg/pkg.sh
COPY packages/05-cutefish-deps/14-seatd/ ./packages/05-cutefish-deps/14-seatd/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/14-seatd/pkg.sh
COPY packages/05-cutefish-deps/15-xorgproto/ ./packages/05-cutefish-deps/15-xorgproto/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/15-xorgproto/pkg.sh
COPY packages/05-cutefish-deps/16-libXau/ ./packages/05-cutefish-deps/16-libXau/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/16-libXau/pkg.sh
COPY packages/05-cutefish-deps/17-xcb-proto/ ./packages/05-cutefish-deps/17-xcb-proto/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/17-xcb-proto/pkg.sh
COPY packages/05-cutefish-deps/18-libxcb/ ./packages/05-cutefish-deps/18-libxcb/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/18-libxcb/pkg.sh
COPY packages/05-cutefish-deps/19-xtrans/ ./packages/05-cutefish-deps/19-xtrans/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/19-xtrans/pkg.sh
COPY packages/05-cutefish-deps/20-libX11/ ./packages/05-cutefish-deps/20-libX11/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/20-libX11/pkg.sh
COPY packages/05-cutefish-deps/21-libXrender/ ./packages/05-cutefish-deps/21-libXrender/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/21-libXrender/pkg.sh
COPY packages/05-cutefish-deps/22-libXfixes/ ./packages/05-cutefish-deps/22-libXfixes/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/22-libXfixes/pkg.sh
COPY packages/05-cutefish-deps/23-libXcursor/ ./packages/05-cutefish-deps/23-libXcursor/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/23-libXcursor/pkg.sh
COPY packages/05-cutefish-deps/24-fuse3/ ./packages/05-cutefish-deps/24-fuse3/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/24-fuse3/pkg.sh
COPY packages/05-cutefish-deps/25-cutefish-ghostty-vt/ ./packages/05-cutefish-deps/25-cutefish-ghostty-vt/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/25-cutefish-ghostty-vt/pkg.sh
COPY packages/05-cutefish-deps/26-libical/ ./packages/05-cutefish-deps/26-libical/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/26-libical/pkg.sh
COPY packages/05-cutefish-deps/27-libzip/ ./packages/05-cutefish-deps/27-libzip/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/05-cutefish-deps/27-libzip/pkg.sh

# --- STAGE 5E: Camada 09-desktop-services (exFAT, UPower, BlueZ, Vulkan Loader) ---
FROM pkg-builder AS stage-desktop-services
COPY --from=stage-cutefish-deps /build/out ./out

COPY packages/09-desktop-services/01-exfatprogs/ ./packages/09-desktop-services/01-exfatprogs/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/09-desktop-services/01-exfatprogs/pkg.sh
COPY packages/09-desktop-services/02-libgudev/ ./packages/09-desktop-services/02-libgudev/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/09-desktop-services/02-libgudev/pkg.sh
COPY packages/09-desktop-services/03-upower/ ./packages/09-desktop-services/03-upower/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/09-desktop-services/03-upower/pkg.sh
COPY packages/09-desktop-services/04-bluez/ ./packages/09-desktop-services/04-bluez/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/09-desktop-services/04-bluez/pkg.sh
COPY packages/09-desktop-services/05-vulkan-headers/ ./packages/09-desktop-services/05-vulkan-headers/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/09-desktop-services/05-vulkan-headers/pkg.sh
COPY packages/09-desktop-services/06-vulkan-loader/ ./packages/09-desktop-services/06-vulkan-loader/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/09-desktop-services/06-vulkan-loader/pkg.sh

# --- STAGE 5F: Camada 10-vulkan-mesa (LLVM + libglvnd + Mesa 26.3 com NVK/RADV/ANV/Zink) ---
FROM pkg-builder AS stage-vulkan-mesa
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
    bindgen llvm-19-dev libclang-19-dev libclang-cpp19-dev libclc-19-dev libllvmspirvlib-19-dev \
    spirv-tools libelf-dev libxml2-dev zlib1g-dev libzstd-dev
COPY --from=stage-desktop-services /build/out ./out

# substitui o pacote mesa mínimo da VM pelo mesa completo com Vulkan (NVK/RADV/ANV/VirtIO/Lavapipe) + LLVM
RUN rm -f out/pkgs/mesa-*.tar.zst

COPY packages/10-vulkan-mesa/00-elfutils/ ./packages/10-vulkan-mesa/00-elfutils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/10-vulkan-mesa/00-elfutils/pkg.sh
COPY packages/10-vulkan-mesa/01-llvm/ ./packages/10-vulkan-mesa/01-llvm/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/10-vulkan-mesa/01-llvm/pkg.sh
COPY packages/10-vulkan-mesa/01a-libdrm/ ./packages/10-vulkan-mesa/01a-libdrm/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/10-vulkan-mesa/01a-libdrm/pkg.sh
COPY packages/10-vulkan-mesa/01a2-libXext/ ./packages/10-vulkan-mesa/01a2-libXext/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/10-vulkan-mesa/01a2-libXext/pkg.sh
COPY packages/10-vulkan-mesa/01b-libglvnd/ ./packages/10-vulkan-mesa/01b-libglvnd/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/10-vulkan-mesa/01b-libglvnd/pkg.sh
COPY packages/10-vulkan-mesa/02-mesa-full/ ./packages/10-vulkan-mesa/02-mesa-full/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/10-vulkan-mesa/02-mesa-full/pkg.sh

# --- STAGE 5G: Camada 07-flatpak (Flatpak + OSTree + Bubblewrap + XDG Portals) ---
FROM pkg-builder AS stage-flatpak
COPY --from=stage-vulkan-mesa /build/out ./out

COPY packages/07-flatpak/01-libseccomp/ ./packages/07-flatpak/01-libseccomp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/01-libseccomp/pkg.sh
COPY packages/07-flatpak/02-libarchive/ ./packages/07-flatpak/02-libarchive/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/02-libarchive/pkg.sh
COPY packages/07-flatpak/03-json-glib/ ./packages/07-flatpak/03-json-glib/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/03-json-glib/pkg.sh
COPY packages/07-flatpak/04-libgpg-error/ ./packages/07-flatpak/04-libgpg-error/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/04-libgpg-error/pkg.sh
COPY packages/07-flatpak/05-libassuan/ ./packages/07-flatpak/05-libassuan/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/05-libassuan/pkg.sh
COPY packages/07-flatpak/06-libgcrypt/ ./packages/07-flatpak/06-libgcrypt/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/06-libgcrypt/pkg.sh
COPY packages/07-flatpak/07-libksba/ ./packages/07-flatpak/07-libksba/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/07-libksba/pkg.sh
COPY packages/07-flatpak/08-npth/ ./packages/07-flatpak/08-npth/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/08-npth/pkg.sh
COPY packages/07-flatpak/09-gnupg/ ./packages/07-flatpak/09-gnupg/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/09-gnupg/pkg.sh
COPY packages/07-flatpak/10-gpgme/ ./packages/07-flatpak/10-gpgme/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/10-gpgme/pkg.sh
COPY packages/07-flatpak/11-libyaml/ ./packages/07-flatpak/11-libyaml/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/11-libyaml/pkg.sh
COPY packages/07-flatpak/12-appstream/ ./packages/07-flatpak/12-appstream/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/12-appstream/pkg.sh
COPY packages/07-flatpak/13-bubblewrap/ ./packages/07-flatpak/13-bubblewrap/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/13-bubblewrap/pkg.sh
COPY packages/07-flatpak/14-xdg-dbus-proxy/ ./packages/07-flatpak/14-xdg-dbus-proxy/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/14-xdg-dbus-proxy/pkg.sh
COPY packages/07-flatpak/14a-e2fsprogs/ ./packages/07-flatpak/14a-e2fsprogs/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/14a-e2fsprogs/pkg.sh
COPY packages/07-flatpak/15-ostree/ ./packages/07-flatpak/15-ostree/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/15-ostree/pkg.sh
COPY packages/07-flatpak/15a-gdk-pixbuf/ ./packages/07-flatpak/15a-gdk-pixbuf/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/15a-gdk-pixbuf/pkg.sh
COPY packages/07-flatpak/16-flatpak/ ./packages/07-flatpak/16-flatpak/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/16-flatpak/pkg.sh
COPY packages/07-flatpak/17-xdg-desktop-portal/ ./packages/07-flatpak/17-xdg-desktop-portal/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/07-flatpak/17-xdg-desktop-portal/pkg.sh

# --- STAGE 5H: Camada 11-desktop-experience (udisks2, power-profiles, BT audio, XWayland, oo7, plymouth, libmpv, git, gh, just) ---
FROM pkg-builder AS stage-desktop-experience
COPY --from=stage-flatpak /build/out ./out

# substitui o pipewire sem Bluetooth pelo pipewire com BlueZ5 (SBC/Opus/HSP/HFP)
RUN rm -f out/pkgs/pipewire-*.tar.zst

COPY packages/11-desktop-experience/01-gmp/ ./packages/11-desktop-experience/01-gmp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/01-gmp/pkg.sh
COPY packages/11-desktop-experience/02-mpfr/ ./packages/11-desktop-experience/02-mpfr/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/02-mpfr/pkg.sh
COPY packages/11-desktop-experience/03-libbytesize/ ./packages/11-desktop-experience/03-libbytesize/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/03-libbytesize/pkg.sh
COPY packages/11-desktop-experience/03a-json-c/ ./packages/11-desktop-experience/03a-json-c/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/03a-json-c/pkg.sh
COPY packages/11-desktop-experience/03b-lvm2/ ./packages/11-desktop-experience/03b-lvm2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/03b-lvm2/pkg.sh
COPY packages/11-desktop-experience/03c-cryptsetup/ ./packages/11-desktop-experience/03c-cryptsetup/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/03c-cryptsetup/pkg.sh
COPY packages/11-desktop-experience/03d-keyutils/ ./packages/11-desktop-experience/03d-keyutils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/03d-keyutils/pkg.sh
COPY packages/11-desktop-experience/03e-libnvme/ ./packages/11-desktop-experience/03e-libnvme/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/03e-libnvme/pkg.sh
COPY packages/11-desktop-experience/04-libblockdev/ ./packages/11-desktop-experience/04-libblockdev/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/04-libblockdev/pkg.sh
COPY packages/11-desktop-experience/04a-libatasmart/ ./packages/11-desktop-experience/04a-libatasmart/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/04a-libatasmart/pkg.sh
COPY packages/11-desktop-experience/05-udisks2/ ./packages/11-desktop-experience/05-udisks2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/05-udisks2/pkg.sh
COPY packages/11-desktop-experience/06-power-profiles-daemon/ ./packages/11-desktop-experience/06-power-profiles-daemon/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/06-power-profiles-daemon/pkg.sh
COPY packages/11-desktop-experience/07-sbc/ ./packages/11-desktop-experience/07-sbc/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/07-sbc/pkg.sh
COPY packages/11-desktop-experience/08-pipewire-bt/ ./packages/11-desktop-experience/08-pipewire-bt/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/08-pipewire-bt/pkg.sh
COPY packages/11-desktop-experience/09-libXdmcp/ ./packages/11-desktop-experience/09-libXdmcp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/09-libXdmcp/pkg.sh
COPY packages/11-desktop-experience/10-libfontenc/ ./packages/11-desktop-experience/10-libfontenc/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/10-libfontenc/pkg.sh
COPY packages/11-desktop-experience/11-libXfont2/ ./packages/11-desktop-experience/11-libXfont2/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/11-libXfont2/pkg.sh
COPY packages/11-desktop-experience/12-libxcvt/ ./packages/11-desktop-experience/12-libxcvt/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/12-libxcvt/pkg.sh
COPY packages/11-desktop-experience/13-libxkbfile/ ./packages/11-desktop-experience/13-libxkbfile/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/13-libxkbfile/pkg.sh
COPY packages/11-desktop-experience/14-xkbcomp/ ./packages/11-desktop-experience/14-xkbcomp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/14-xkbcomp/pkg.sh
COPY packages/11-desktop-experience/15-libepoxy/ ./packages/11-desktop-experience/15-libepoxy/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/15-libepoxy/pkg.sh
COPY packages/11-desktop-experience/15a-libxshmfence/ ./packages/11-desktop-experience/15a-libxshmfence/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/15a-libxshmfence/pkg.sh
COPY packages/11-desktop-experience/16-xwayland/ ./packages/11-desktop-experience/16-xwayland/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/16-xwayland/pkg.sh
COPY packages/11-desktop-experience/17-shared-mime-info/ ./packages/11-desktop-experience/17-shared-mime-info/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/17-shared-mime-info/pkg.sh
COPY packages/11-desktop-experience/18-desktop-file-utils/ ./packages/11-desktop-experience/18-desktop-file-utils/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/18-desktop-file-utils/pkg.sh
COPY packages/11-desktop-experience/19-libsecret/ ./packages/11-desktop-experience/19-libsecret/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/19-libsecret/pkg.sh
COPY packages/11-desktop-experience/20-oo7/ ./packages/11-desktop-experience/20-oo7/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/20-oo7/pkg.sh
COPY packages/11-desktop-experience/22-accountsservice/ ./packages/11-desktop-experience/22-accountsservice/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/22-accountsservice/pkg.sh
COPY packages/11-desktop-experience/23-hicolor-icon-theme/ ./packages/11-desktop-experience/23-hicolor-icon-theme/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/23-hicolor-icon-theme/pkg.sh
COPY packages/11-desktop-experience/24-jimtcl/ ./packages/11-desktop-experience/24-jimtcl/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/24-jimtcl/pkg.sh
COPY packages/11-desktop-experience/25-usb-modeswitch/ ./packages/11-desktop-experience/25-usb-modeswitch/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/25-usb-modeswitch/pkg.sh
COPY packages/11-desktop-experience/26-usb-modeswitch-data/ ./packages/11-desktop-experience/26-usb-modeswitch-data/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/26-usb-modeswitch-data/pkg.sh
COPY packages/11-desktop-experience/27-plymouth/ ./packages/11-desktop-experience/27-plymouth/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/27-plymouth/pkg.sh
COPY packages/11-desktop-experience/28-libplacebo/ ./packages/11-desktop-experience/28-libplacebo/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/28-libplacebo/pkg.sh
COPY packages/11-desktop-experience/28a-fribidi/ ./packages/11-desktop-experience/28a-fribidi/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/28a-fribidi/pkg.sh
COPY packages/11-desktop-experience/28b-libass/ ./packages/11-desktop-experience/28b-libass/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/28b-libass/pkg.sh
COPY packages/11-desktop-experience/29-libmpv/ ./packages/11-desktop-experience/29-libmpv/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/29-libmpv/pkg.sh
COPY packages/11-desktop-experience/32-git/ ./packages/11-desktop-experience/32-git/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/32-git/pkg.sh
COPY packages/11-desktop-experience/33-gh/ ./packages/11-desktop-experience/33-gh/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/33-gh/pkg.sh
COPY packages/11-desktop-experience/34-just/ ./packages/11-desktop-experience/34-just/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/34-just/pkg.sh
COPY packages/11-desktop-experience/35-libsndfile/ ./packages/11-desktop-experience/35-libsndfile/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/35-libsndfile/pkg.sh
COPY packages/11-desktop-experience/36-libpulse/ ./packages/11-desktop-experience/36-libpulse/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/36-libpulse/pkg.sh
COPY packages/11-desktop-experience/37-libmtp/ ./packages/11-desktop-experience/37-libmtp/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/37-libmtp/pkg.sh
COPY packages/11-desktop-experience/38-cups/ ./packages/11-desktop-experience/38-cups/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/11-desktop-experience/38-cups/pkg.sh

# --- STAGE 5I: Camada 06-cutefish (Bromélia base: toolkit, framework, core, icons, wallpapers) ---
FROM pkg-builder AS stage-cutefish
COPY --from=stage-desktop-experience /build/out ./out

COPY bromelia/toolkit/ ./bromelia/toolkit/
COPY packages/06-cutefish/01-cutefish-toolkit/ ./packages/06-cutefish/01-cutefish-toolkit/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/06-cutefish/01-cutefish-toolkit/pkg.sh
COPY bromelia/framework/ ./bromelia/framework/
COPY packages/06-cutefish/02-cutefish-framework/ ./packages/06-cutefish/02-cutefish-framework/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/06-cutefish/02-cutefish-framework/pkg.sh
COPY bromelia/core/ ./bromelia/core/
COPY packages/06-cutefish/04-cutefish-core/ ./packages/06-cutefish/04-cutefish-core/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/06-cutefish/04-cutefish-core/pkg.sh
COPY bromelia/icons/ ./bromelia/icons/
COPY packages/06-cutefish/05-cutefish-icons/ ./packages/06-cutefish/05-cutefish-icons/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/06-cutefish/05-cutefish-icons/pkg.sh
COPY bromelia/wallpapers/ ./bromelia/wallpapers/
COPY packages/06-cutefish/06-cutefish-wallpapers/ ./packages/06-cutefish/06-cutefish-wallpapers/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/06-cutefish/06-cutefish-wallpapers/pkg.sh

# --- STAGE 5I-1: Firmware de hardware real (extraído em RAM tmpfs) ---
FROM builder AS stage-firmware
ARG FIRMWARE_VER
ARG REGDB_VER=2026.09.03
ARG SOF_VER=2026.09.2
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -e; \
    f="/cache/linux-firmware-${FIRMWARE_VER}.tar.xz"; \
    ( flock 9; \
      if [ ! -s "$f" ] || ! xz -t "$f" 2>/dev/null; then \
          rm -f "$f"; \
          tmp="$(mktemp "$f.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://cdn.kernel.org/pub/linux/kernel/firmware/linux-firmware-${FIRMWARE_VER}.tar.xz" \
          && mv "$tmp" "$f"; \
      fi ) 9>"$f.lock"; \
    mkdir -p /tmp/fw /fw; \
    tar -xJf "$f" -C /tmp/fw --strip-components=1 \
       --wildcards \
       '*/WHENCE' '*/nvidia' '*/amdgpu' '*/amd' '*/i915' '*/xe' '*/intel' \
       '*/rtw88' '*/rtw89' '*/rtl_bt' '*/rtl_nic' '*/mediatek' \
       '*/ath11k' '*/ath12k' '*/brcm' '*/cypress' '*/ath10k' '*/ath9k_htc' '*/rtlwifi' \
       '*/qca' '*/ar3k' '*/ath3k-1.fw' '*/cirrus' '*/rt28*.bin' '*/rt30*.bin' '*/rt3290.bin'; \
    cp -a /tmp/fw/nvidia /tmp/fw/amdgpu /tmp/fw/amd /tmp/fw/i915 /tmp/fw/xe /tmp/fw/intel \
       /tmp/fw/rtw88 /tmp/fw/rtw89 /tmp/fw/rtl_bt /tmp/fw/rtl_nic /tmp/fw/mediatek \
       /tmp/fw/ath11k /tmp/fw/ath12k /tmp/fw/brcm /tmp/fw/cypress /tmp/fw/ath10k \
       /tmp/fw/ath9k_htc /tmp/fw/rtlwifi /tmp/fw/qca /tmp/fw/ar3k /tmp/fw/cirrus /fw/; \
    cp -a /tmp/fw/ath3k-1.fw /tmp/fw/rt28*.bin /tmp/fw/rt30*.bin /tmp/fw/rt3290.bin /fw/ 2>/dev/null || true; \
    awk '/^Link: / { dst=$2; sub(/^Link: [^ ]+ -> /, ""); print dst "\t" $0 }' /tmp/fw/WHENCE | \
       while IFS="$(printf '\t')" read -r dst src; do \
           case "$dst" in \
               nvidia/*|amdgpu/*|amd/*|i915/*|xe/*|intel/*|iwlwifi-*|rtw88/*|rtw89/*|rtl_bt/*|rtl_nic/*|mediatek/*|mt7601u.bin|ath11k/*|ath12k/*|brcm/*|cypress/*|ath10k/*|ath9k_htc/*|rtlwifi/*|qca/*|ar3k/*|ath3k-1.fw|cirrus/*|rt28*.bin|rt30*.bin|rt3290.bin) \
                   mkdir -p "/fw/$(dirname "$dst")"; \
                   ln -sfn "$src" "/fw/$dst"; \
                   ;; \
           esac; \
       done; \
    rm -rf /tmp/fw; \
    s="/cache/sof-bin-${SOF_VER}.tar.gz"; \
    ( flock 9; \
      if [ ! -s "$s" ]; then \
          tmp="$(mktemp "$s.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/thesofproject/sof-bin/releases/download/v${SOF_VER}/sof-bin-${SOF_VER}.tar.gz" \
          && mv "$tmp" "$s"; \
      fi ) 9>"$s.lock"; \
    mkdir -p /tmp/sof /fw/intel; \
    tar -xzf "$s" -C /tmp/sof --strip-components=1; \
    cp -a /tmp/sof/sof /tmp/sof/sof-ace-tplg /tmp/sof/sof-ipc4 /tmp/sof/sof-ipc4-lib /tmp/sof/sof-ipc4-tplg /tmp/sof/sof-tplg /fw/intel/; \
    rm -rf /tmp/sof; \
    r="/cache/wireless-regdb-${REGDB_VER}.tar.xz"; \
    ( flock 9; \
      if [ ! -s "$r" ]; then \
          tmp="$(mktemp "$r.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://cdn.kernel.org/pub/software/network/wireless-regdb/wireless-regdb-${REGDB_VER}.tar.xz" \
          && mv "$tmp" "$r"; \
      fi ) 9>"$r.lock"; \
    mkdir -p /tmp/regdb; \
    tar -xJf "$r" -C /tmp/regdb --strip-components=1; \
    install -Dm644 /tmp/regdb/regulatory.db /fw/regulatory.db; \
    install -Dm644 /tmp/regdb/regulatory.db.p7s /fw/regulatory.db.p7s; \
    rm -rf /tmp/regdb

# --- STAGE 5I-2: Assets estáticos (tzdata, fontes, cursores, NerdFonts, fastfetch, flathub repo) ---
FROM builder AS stage-assets
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    tzdata locales fonts-dejavu-core fonts-noto-mono fonts-noto-core fonts-noto-color-emoji \
    fonts-inter fonts-liberation2 fonts-crosextra-carlito fonts-crosextra-caladea \
    fonts-jetbrains-mono fonts-firacode fonts-roboto fonts-open-sans fonts-cantarell \
    fonts-droid-fallback fonts-nanum fonts-symbola adwaita-icon-theme \
    && mkdir -p /assets/Resources/fonts /assets/Resources/icons/Adwaita /assets/Resources/icons/default /assets/Binaries \
    && cp -a /usr/share/zoneinfo /assets/Resources/zoneinfo \
    && cp -a /usr/share/fonts/truetype/* /assets/Resources/fonts/ \
    && find /assets/Resources/fonts/nanum -type f ! -name 'NanumGothic.ttf' ! -name 'NanumGothicBold.ttf' -delete 2>/dev/null || true \
    && (find /usr/share/fonts/opentype -mindepth 1 -maxdepth 1 -exec cp -a {} /assets/Resources/fonts/ \; 2>/dev/null || true) \
    && cp -a /usr/share/icons/Adwaita/cursors /assets/Resources/icons/Adwaita/cursors \
    && printf '[Icon Theme]\nName=Adwaita\n' > /assets/Resources/icons/Adwaita/index.theme \
    && printf '[Icon Theme]\nName=Default\nInherits=Adwaita\n' > /assets/Resources/icons/default/index.theme \
    && ln -s ../Adwaita/cursors /assets/Resources/icons/default/cursors
ARG FASTFETCH_VER=2.73.1
ARG NERDFONTS_VER=3.5.1
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    ff="/cache/fastfetch-${FASTFETCH_VER}-linux-amd64.tar.gz"; \
    ( flock 9; \
      if [ ! -s "$ff" ]; then \
          tmp="$(mktemp "$ff.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/fastfetch-cli/fastfetch/releases/download/${FASTFETCH_VER}/fastfetch-linux-amd64.tar.gz" \
          && mv "$tmp" "$ff"; \
      fi ) 9>"$ff.lock"; \
    mkdir -p /tmp/ff && tar -xzf "$ff" -C /tmp/ff; \
    install -Dm755 /tmp/ff/*/usr/bin/fastfetch /assets/Binaries/fastfetch; \
    rm -rf /tmp/ff; \
    nf="/cache/NerdFontsSymbolsOnly-${NERDFONTS_VER}.zip"; \
    ( flock 9; \
      if [ ! -s "$nf" ]; then \
          tmp="$(mktemp "$nf.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/ryanoasis/nerd-fonts/releases/download/v${NERDFONTS_VER}/NerdFontsSymbolsOnly.zip" \
          && mv "$tmp" "$nf"; \
      fi ) 9>"$nf.lock"; \
    rm -rf /tmp/nerd-fonts; \
    python3 -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' "$nf" /tmp/nerd-fonts; \
    install -d /assets/Resources/fonts/nerd; \
    install -m644 /tmp/nerd-fonts/SymbolsNerdFontMono-Regular.ttf /assets/Resources/fonts/nerd/; \
    install -m644 /tmp/nerd-fonts/SymbolsNerdFont-Regular.ttf /assets/Resources/fonts/nerd/; \
    install -m644 /tmp/nerd-fonts/LICENSE /assets/Resources/fonts/nerd/LICENSE; \
    rm -rf /tmp/nerd-fonts; \
    fh="/cache/flathub.flatpakrepo"; \
    ( flock 9; \
      if [ ! -s "$fh" ]; then \
          tmp="$(mktemp "$fh.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://dl.flathub.org/repo/flathub.flatpakrepo" \
          && mv "$tmp" "$fh"; \
      fi ) 9>"$fh.lock"; \
    install -Dm644 "$fh" /assets/Resources/flathub.flatpakrepo

# --- STAGE 5I-3: Instalador Rust TUI (build incremental com cache de target/) ---
FROM pkg-builder AS stage-lirio-install
COPY tools/lirio-install/ ./tools/lirio-install/
RUN --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=cache,id=lirio-install-target,target=/build/tools/lirio-install/target \
    cd tools/lirio-install && cargo build --release \
    && install -Dm755 target/release/lirio-install /lirio-install \
    && strip /lirio-install

# --- STAGE 5I-3B: Escalonadores sched_ext (scx_lirio_turbo + scx_lirio_lowlat) + lirio-hwinfo ---
FROM builder AS stage-scx
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    clang llvm bpftool libbpf-dev libelf-dev zlib1g-dev
COPY tools/scx-lirio/ /src/scx-lirio/
COPY tools/lirio-hwinfo/ /src/lirio-hwinfo/
RUN set -eu; mkdir -p /scx; \
    cd /src/scx-lirio; \
    for s in scx_lirio_turbo scx_lirio_lowlat; do \
        clang -O2 -g -target bpf -D__TARGET_ARCH_x86 -I. -c "${s}.bpf.c" -o "${s}.bpf.o"; \
        bpftool gen skeleton "${s}.bpf.o" > "${s}.skel.h"; \
        gcc -O2 -Wall -I. "${s}.c" -o "/scx/${s}" -Wl,-Bstatic -lbpf -Wl,-Bdynamic -lelf -lz; \
        strip --strip-unneeded "/scx/${s}"; \
    done; \
    gcc -O2 -Wall /src/lirio-hwinfo/lirio-hwinfo.c -o /scx/lirio-hwinfo; \
    strip --strip-unneeded /scx/lirio-hwinfo

# --- STAGE 5I-3C: Splash nativo de boot/shutdown (lirio-splash estático em C, DRM/KMS + fbdev) ---
FROM builder AS stage-lirio-splash
COPY tools/lirio-splash/ /src/lirio-splash/
RUN set -eu; mkdir -p /out; \
    cd /src/lirio-splash; \
    python3 gen-logo.py logo.png logo_data.h; \
    gcc -O2 -Wall -Wextra -Werror -std=gnu11 -static -march=x86-64-v2 \
        lirio-splash.c -o /out/lirio-splash -lm; \
    strip --strip-unneeded /out/lirio-splash

# --- STAGE 5I-4: Docker Engine + Buildx + Distrobox (extraído em RAM tmpfs) ---
FROM builder AS stage-docker
ARG DOCKER_VER=29.10.2
ARG BUILDX_VER=0.39.1
ARG DISTROBOX_VER=1.8.2.6
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    d="/cache/docker-${DOCKER_VER}.tgz"; \
    ( flock 9; \
      if [ ! -s "$d" ]; then \
          tmp="$(mktemp "$d.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://download.docker.com/linux/static/stable/x86_64/docker-${DOCKER_VER}.tgz" \
          && mv "$tmp" "$d"; \
      fi ) 9>"$d.lock"; \
    mkdir -p /tmp/docker /docker/Binaries /docker/Libraries/docker/cli-plugins; \
    tar -xzf "$d" -C /tmp/docker --strip-components=1; \
    install -m755 /tmp/docker/* /docker/Binaries/; \
    rm -rf /tmp/docker; \
    bx="/cache/buildx-v${BUILDX_VER}.linux-amd64"; \
    ( flock 9; \
      if [ ! -s "$bx" ]; then \
          tmp="$(mktemp "$bx.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/docker/buildx/releases/download/v${BUILDX_VER}/buildx-v${BUILDX_VER}.linux-amd64" \
          && mv "$tmp" "$bx"; \
      fi ) 9>"$bx.lock"; \
    install -m755 "$bx" /docker/Libraries/docker/cli-plugins/docker-buildx; \
    db="/cache/distrobox-${DISTROBOX_VER}.tar.gz"; \
    ( flock 9; \
      if [ ! -s "$db" ]; then \
          tmp="$(mktemp "$db.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/89luca89/distrobox/archive/refs/tags/${DISTROBOX_VER}.tar.gz" \
          && mv "$tmp" "$db"; \
      fi ) 9>"$db.lock"; \
    mkdir -p /tmp/db /tmp/db-inst; \
    tar -xzf "$db" -C /tmp/db --strip-components=1; \
    /tmp/db/install -P /tmp/db-inst; \
    install -m755 /tmp/db-inst/bin/distrobox* /docker/Binaries/; \
    rm -rf /tmp/db /tmp/db-inst

# --- STAGE 5I-5: NVIDIA userspace (extraído em RAM tmpfs) ---
FROM builder AS stage-nvidia
ARG NVIDIA_VER
COPY scripts/stage-nvidia.sh /usr/local/bin/stage-nvidia.sh
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    run="/cache/NVIDIA-Linux-x86_64-${NVIDIA_VER}.run"; \
    ( flock 9; \
      if [ ! -s "$run" ]; then \
          tmp="$(mktemp "$run.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://us.download.nvidia.com/XFree86/Linux-x86_64/${NVIDIA_VER}/NVIDIA-Linux-x86_64-${NVIDIA_VER}.run" \
          && mv "$tmp" "$run"; \
      fi ) 9>"$run.lock"; \
    rm -rf /tmp/nv /nvidia; \
    sh "$run" --extract-only --target /tmp/nv >/dev/null; \
    bash /usr/local/bin/stage-nvidia.sh /tmp/nv /nvidia "${NVIDIA_VER}"; \
    rm -rf /tmp/nv

# --- STAGE 5I-6: Raven-Bromélia guest Windows PE components (MinGW-w64 13+ em Fedora 43 pinada, camadas por componente) ---
FROM fedora:43@sha256:f01112b9a1f1d0504ad962d9adfa401425033f8ab067e0a821904ebdde5b8ca5 AS stage-raven-guest
RUN dnf install -y --setopt=install_weak_deps=False \
        gcc gcc-c++ clang bison patch python3 git curl tar xz unzip zstd \
        mingw64-gcc mingw64-gcc-c++ mingw32-gcc mingw32-gcc-c++ wine-devel \
    && dnf clean all
WORKDIR /raven-src
COPY bromelia/raven-bromelia/scripts/downloads.py \
     bromelia/raven-bromelia/scripts/component_licenses.py \
     bromelia/raven-bromelia/scripts/provision-graphics.py \
     bromelia/raven-bromelia/scripts/provision-roots.py \
     bromelia/raven-bromelia/scripts/provision-installer.py \
     bromelia/raven-bromelia/scripts/provision-rtl.py \
     bromelia/raven-bromelia/scripts/provision-controls.py \
     ./scripts/
COPY bromelia/raven-bromelia/native/graphics/backends.json ./native/graphics/
COPY bromelia/raven-bromelia/native/nt/code_signing_roots.inc ./native/nt/
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    mkdir -p /raven-components; \
    python3 scripts/provision-graphics.py --destination /raven-components/graphics; \
    rm -f /raven-components/graphics/*.tar.*; \
    python3 scripts/provision-roots.py --output /raven-components/roots
COPY bromelia/raven-bromelia/native/guest/raven-installer/ ./native/guest/raven-installer/
COPY bromelia/raven-bromelia/native/guest/raven-cabinet/ ./native/guest/raven-cabinet/
COPY bromelia/raven-bromelia/native/guest/raven-sxs/ ./native/guest/raven-sxs/
COPY bromelia/raven-bromelia/native/guest/raven-rpcrt4/ ./native/guest/raven-rpcrt4/
COPY bromelia/raven-bromelia/native/guest/raven-msi/ ./native/guest/raven-msi/
COPY bromelia/raven-bromelia/native/guest/raven-storage/ ./native/guest/raven-storage/
COPY bromelia/raven-bromelia/native/guest/raven-msxml3/ ./native/guest/raven-msxml3/
COPY bromelia/raven-bromelia/native/guest/raven-atl100/ ./native/guest/raven-atl100/
COPY bromelia/raven-bromelia/native/guest/raven-oleaut32/ ./native/guest/raven-oleaut32/
COPY bromelia/raven-bromelia/native/guest/raven-propsys/ ./native/guest/raven-propsys/
COPY bromelia/raven-bromelia/native/guest/raven-mlang/ ./native/guest/raven-mlang/
COPY bromelia/raven-bromelia/native/guest/raven-windowscodecs/ ./native/guest/raven-windowscodecs/
COPY bromelia/raven-bromelia/native/guest/raven-gdiplus/ ./native/guest/raven-gdiplus/
COPY bromelia/raven-bromelia/native/guest/raven-urlmon/ ./native/guest/raven-urlmon/
COPY bromelia/raven-bromelia/native/guest/raven-riched20/ ./native/guest/raven-riched20/
COPY bromelia/raven-bromelia/native/guest/raven-msvfw32/ ./native/guest/raven-msvfw32/
COPY bromelia/raven-bromelia/native/guest/raven-xmllite/ ./native/guest/raven-xmllite/
COPY bromelia/raven-bromelia/native/guest/raven-appx/ ./native/guest/raven-appx/
COPY bromelia/raven-bromelia/native/guest/raven-setupapi/ ./native/guest/raven-setupapi/
COPY bromelia/raven-bromelia/native/guest/raven-advpack/ ./native/guest/raven-advpack/
COPY bromelia/raven-bromelia/native/guest/raven-mspatcha/ ./native/guest/raven-mspatcha/
COPY bromelia/raven-bromelia/native/guest/raven-vbscript/ ./native/guest/raven-vbscript/
COPY bromelia/raven-bromelia/native/guest/raven-scrrun/ ./native/guest/raven-scrrun/
COPY bromelia/raven-bromelia/native/guest/raven-wshom/ ./native/guest/raven-wshom/
COPY bromelia/raven-bromelia/native/guest/raven-jscript/ ./native/guest/raven-jscript/
COPY bromelia/raven-bromelia/native/guest/raven-comctl32/ ./native/guest/raven-comctl32/
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    python3 scripts/provision-installer.py --output /raven-components/installer; \
    python3 scripts/provision-installer.py --arch x86 --output /raven-components/installer32
COPY bromelia/raven-bromelia/native/guest/raven-rtl/ ./native/guest/raven-rtl/
COPY bromelia/raven-bromelia/native/guest/raven-user32/ ./native/guest/raven-user32/
COPY bromelia/raven-bromelia/native/guest/raven-shell/ ./native/guest/raven-shell/
COPY bromelia/raven-bromelia/native/guest/raven-control/ ./native/guest/raven-control/
COPY bromelia/raven-bromelia/native/guest/raven-dism/ ./native/guest/raven-dism/
COPY bromelia/raven-bromelia/native/guest/raven-dwrite/ ./native/guest/raven-dwrite/
COPY bromelia/raven-bromelia/native/guest/raven-d2d1/ ./native/guest/raven-d2d1/
COPY bromelia/raven-bromelia/native/guest/raven-uianimation/ ./native/guest/raven-uianimation/
COPY bromelia/raven-bromelia/native/guest/raven-crt/ ./native/guest/raven-crt/
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    python3 scripts/provision-rtl.py --output /raven-components/rtl; \
    python3 scripts/provision-controls.py --output /raven-components/controls; \
    python3 scripts/provision-controls.py --arch x86 --output /raven-components/controls32

# --- STAGE 5I-6B: Raven-Bromélia CMake Windows PE components (MinGW-w64 13+ em Fedora 43, preserva cache do stage-raven-guest) ---
FROM stage-raven-guest AS stage-raven-pe
RUN dnf install -y --setopt=install_weak_deps=False cmake ninja-build \
    && dnf clean all
COPY bromelia/raven-bromelia/ ./
RUN --mount=type=tmpfs,target=/tmp \
    set -eu; \
    cmake -S . -B /tmp/pe-build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DRAVEN_CARGO=/bin/true \
        -DRAVEN_DESKTOP_WAYLAND=OFF \
        -DRAVEN_RTL_COMPONENT_PATH=/raven-components/rtl/raven-rtl.dll \
        -DRAVEN_CONTROLS_COMPONENT_DIR=/raven-components/controls \
        -DRAVEN_CONTROLS32_COMPONENT_DIR=/raven-components/controls32 \
        -DRAVEN_INSTALLER_COMPONENT_DIR=/raven-components/installer \
        -DRAVEN_INSTALLER32_COMPONENT_DIR=/raven-components/installer32 \
        -DRAVEN_ROOT_CERTIFICATE_DIRECTORY=/raven-components/roots; \
    ninja -C /tmp/pe-build -t targets all | cut -d: -f1 > /tmp/all-targets.txt; \
    TARGETS=""; \
    for t in raven_cmd root_certificates \
             raven_rtl_component raven_controls_components raven_controls32_components \
             installer_components_64 installer_components_32; do \
        if grep -Fxq "$t" /tmp/all-targets.txt; then \
            TARGETS="$TARGETS $t"; \
        fi; \
    done; \
    while IFS= read -r rel; do \
        [ -n "$rel" ] || continue; \
        case "$rel" in ../*|*.so) continue ;; esac; \
        if grep -Fxq "native/$rel" /tmp/all-targets.txt; then \
            TARGETS="$TARGETS native/$rel"; \
        fi; \
    done < /tmp/pe-build/native/runtime-components.txt; \
    ninja -C /tmp/pe-build -j"$(nproc)" $TARGETS; \
    rm -f /tmp/all-targets.txt; \
    mkdir -p /raven-pe/x86 /raven-pe/roots; \
    find /tmp/pe-build/native -maxdepth 1 \( -name '*.dll' -o -name '*.ocx' -o -name '*.exe' -o -name '*.com' \) -exec cp -a {} /raven-pe/ \; ; \
    if [ -d /tmp/pe-build/native/x86 ]; then \
        find /tmp/pe-build/native/x86 -maxdepth 1 \( -name '*.dll' -o -name '*.ocx' -o -name '*.exe' -o -name '*.com' \) -exec cp -a {} /raven-pe/x86/ \; ; \
    fi; \
    while IFS= read -r rel; do \
        [ -n "$rel" ] || continue; \
        case "$rel" in ../*|*.so) continue ;; esac; \
        [ -f "/tmp/pe-build/native/$rel" ] || continue; \
        mkdir -p "/raven-pe/$(dirname "$rel")"; \
        cp -a "/tmp/pe-build/native/$rel" "/raven-pe/$rel"; \
    done < /tmp/pe-build/native/runtime-components.txt; \
    cp -a /tmp/pe-build/native/roots/*.crt /raven-pe/roots/; \
    cp -a /raven-components/graphics/dxvk/pe64/*.dll /raven-pe/; \
    cp -a /raven-components/graphics/dxvk/pe32/*.dll /raven-pe/x86/; \
    cp -a /raven-components/graphics/vkd3d-proton/pe64/*.dll /raven-pe/; \
    rm -rf /tmp/pe-build

# --- STAGE 5I-7: Raven-Bromélia host Linux runtime (linkado contra glibc/Wayland/Vulkan do Lírio) ---
FROM pkg-builder AS stage-raven
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update -qq && apt-get install -y -qq --no-install-recommends python3-fonttools libfreetype-dev
COPY --from=stage-desktop-experience /build/out/stage /build/out/stage
COPY --from=stage-raven-pe /raven-pe /raven-pe
COPY bromelia/raven-bromelia/ /raven-src/
RUN --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu; \
    export STAGE_DIR=/build/out/stage; \
    export PATH="$PATH:$STAGE_DIR/usr/bin"; \
    export PKG_CONFIG_PATH="$STAGE_DIR/usr/lib/pkgconfig:$STAGE_DIR/usr/share/pkgconfig"; \
    export PKG_CONFIG_LIBDIR="$PKG_CONFIG_PATH"; \
    git config --global http.version HTTP/1.1; \
    git config --global http.postBuffer 524288000; \
    if [ -d /cache/raven-text/skia ] && [ ! -f /cache/raven-text/skia/BUILD.gn ]; then \
        rm -rf /cache/raven-text/skia; \
    fi; \
    cd /raven-src; \
    python3 scripts/provision-text.py --output /cache/raven-text --jobs "$(nproc)"; \
    cmake -S . -B /tmp/raven-build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_C_FLAGS="-march=x86-64-v2 -O2 -isystem $STAGE_DIR/usr/include -isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/pixman-1 -isystem $STAGE_DIR/usr/include/dbus-1.0 -isystem $STAGE_DIR/usr/lib/dbus-1.0/include" \
        -DCMAKE_CXX_FLAGS="-march=x86-64-v2 -O2 -isystem $STAGE_DIR/usr/include -isystem $STAGE_DIR/usr/include/freetype2 -isystem $STAGE_DIR/usr/include/pixman-1 -isystem $STAGE_DIR/usr/include/dbus-1.0 -isystem $STAGE_DIR/usr/lib/dbus-1.0/include" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DRAVEN_SKIA_SOURCE=/cache/raven-text/skia \
        -DRAVEN_SKIA_LIBRARY=/cache/raven-text/cpu-fonts/libskia.a \
        -DRAVEN_FONT_DIRECTORY=/cache/raven-text/fonts; \
    ninja -C /tmp/raven-build -j"$(nproc)" \
        raven raven-runtime raven-bootstrap raven-bootstrap-linux \
        raven-vulkan-linux intl_nls windows_winmd; \
    OUT=/raven/Libraries/raven-lirio; \
    mkdir -p "$OUT/x86" "$OUT/fonts" "$OUT/WinMetadata" /raven/Binaries; \
    cp -a /raven-pe/. "$OUT/"; \
    for b in raven raven-runtime raven-bootstrap raven-bootstrap-linux raven-vulkan-linux.so; do \
        [ -f "/tmp/raven-build/native/$b" ] || continue; \
        install -m755 "/tmp/raven-build/native/$b" "$OUT/$b"; \
    done; \
    strip --strip-unneeded "$OUT/raven" "$OUT/raven-runtime" || true; \
    cp -a /tmp/raven-build/native/l_intl.nls "$OUT/"; \
    cp -a /tmp/raven-build/native/x86/l_intl.nls "$OUT/x86/"; \
    cp -a /tmp/raven-build/native/WinMetadata/*.winmd "$OUT/WinMetadata/"; \
    cp -a /cache/raven-text/fonts/Liberation*.ttf /cache/raven-text/fonts/RavenSans-* "$OUT/fonts/"; \
    ln -sfn ../Libraries/raven-lirio/raven /raven/Binaries/raven-lirio; \
    ln -sfn raven-lirio /raven/Binaries/raven; \
    rm -rf /tmp/raven-build

# --- STAGE 5J: Camada 08-cutefish-apps (Bromélia apps + compositor por último!) + imagem /System ---
FROM pkg-builder AS system-erofs
COPY --from=stage-cutefish /build/out ./out

COPY bromelia/dm/ ./bromelia/dm/
COPY packages/08-cutefish-apps/01-cutefish-dm/ ./packages/08-cutefish-apps/01-cutefish-dm/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/01-cutefish-dm/pkg.sh
COPY bromelia/settings/ ./bromelia/settings/
COPY packages/08-cutefish-apps/02-cutefish-settings/ ./packages/08-cutefish-apps/02-cutefish-settings/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/02-cutefish-settings/pkg.sh
COPY bromelia/text-editor/ ./bromelia/text-editor/
COPY packages/08-cutefish-apps/03-cutefish-text-editor/ ./packages/08-cutefish-apps/03-cutefish-text-editor/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/03-cutefish-text-editor/pkg.sh
COPY bromelia/calculator/ ./bromelia/calculator/
COPY packages/08-cutefish-apps/04-cutefish-calculator/ ./packages/08-cutefish-apps/04-cutefish-calculator/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/04-cutefish-calculator/pkg.sh
COPY bromelia/clock/ ./bromelia/clock/
COPY packages/08-cutefish-apps/05-cutefish-clock/ ./packages/08-cutefish-apps/05-cutefish-clock/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/05-cutefish-clock/pkg.sh
COPY bromelia/system-monitor/ ./bromelia/system-monitor/
COPY packages/08-cutefish-apps/06-cutefish-system-monitor/ ./packages/08-cutefish-apps/06-cutefish-system-monitor/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/06-cutefish-system-monitor/pkg.sh
COPY bromelia/preview/ ./bromelia/preview/
COPY packages/08-cutefish-apps/07-cutefish-preview/ ./packages/08-cutefish-apps/07-cutefish-preview/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/07-cutefish-preview/pkg.sh
COPY bromelia/terminal/ ./bromelia/terminal/
COPY packages/08-cutefish-apps/09-cutefish-terminal/ ./packages/08-cutefish-apps/09-cutefish-terminal/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/09-cutefish-terminal/pkg.sh
COPY bromelia/calendar/ ./bromelia/calendar/
COPY packages/08-cutefish-apps/11-cutefish-calendar/ ./packages/08-cutefish-apps/11-cutefish-calendar/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/11-cutefish-calendar/pkg.sh
COPY bromelia/filemanager/ ./bromelia/filemanager/
COPY packages/08-cutefish-apps/13-cutefish-filemanager/ ./packages/08-cutefish-apps/13-cutefish-filemanager/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/13-cutefish-filemanager/pkg.sh
COPY bromelia/disk-utility/ ./bromelia/disk-utility/
COPY packages/08-cutefish-apps/14-cutefish-disk-utility/ ./packages/08-cutefish-apps/14-cutefish-disk-utility/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/14-cutefish-disk-utility/pkg.sh
COPY bromelia/video-player/ ./bromelia/video-player/
COPY packages/08-cutefish-apps/15-cutefish-video-player/ ./packages/08-cutefish-apps/15-cutefish-video-player/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/15-cutefish-video-player/pkg.sh
COPY bromelia/xdg-desktop-portal/ ./bromelia/xdg-desktop-portal/
COPY packages/08-cutefish-apps/16-xdg-desktop-portal-cutefish/ ./packages/08-cutefish-apps/16-xdg-desktop-portal-cutefish/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/16-xdg-desktop-portal-cutefish/pkg.sh
COPY bromelia/compositor/ ./bromelia/compositor/
COPY packages/08-cutefish-apps/99-cutefish-compositor/ ./packages/08-cutefish-apps/99-cutefish-compositor/
RUN --mount=type=cache,id=lirio-src,target=/build/out/src \
    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \
    --mount=type=tmpfs,target=/tmp \
    ./scripts/lirio-pkg.sh packages/08-cutefish-apps/99-cutefish-compositor/pkg.sh

COPY scripts/assemble-system.sh ./scripts/
RUN ./scripts/assemble-system.sh out/pkgs /sysroot/img \
    && test -x /sysroot/img/lib/systemd/systemd \
    && test -e /sysroot/img/lib/ld-linux-x86-64.so.2

# módulos do kernel (GPUs físicas, Wi-Fi, Bluetooth, webcams) + depmod
COPY --from=kernel /kmods/lib/modules /sysroot/img/Libraries/modules
RUN KVER=$(basename /sysroot/img/Libraries/modules/*) \
    && /sysroot/img/lib/ld-linux-x86-64.so.2 --library-path /sysroot/img/lib \
       /sysroot/img/bin/depmod -b /sysroot/img "$KVER"

# firmware essencial de hardware real + regulatory.db (cacheado em stage-firmware)
COPY --from=stage-firmware /fw /sysroot/img/Libraries/firmware

# tzdata, fontes, NerdFonts, cursores Adwaita, fastfetch e flathub.flatpakrepo (cacheado em stage-assets)
COPY --from=stage-assets /assets/Resources/ /sysroot/img/Resources/
COPY --from=stage-assets /assets/Binaries/fastfetch /sysroot/img/Binaries/fastfetch

# locales dos 22 idiomas do Cutefish (sequencial para evitar corrida no locale-archive)
RUN --mount=type=bind,from=stage-assets,source=/usr/share/i18n,target=/mnt/i18n \
    set -eu; \
    mkdir -p /sysroot/img/lib/locale; \
    ln -s . /sysroot/img/usr; \
    for loc in en_US pt_BR es_ES fr_FR de_DE it_IT nl_NL pl_PL cs_CZ sv_SE tr_TR ru_RU uk_UA ar_EG ja_JP ko_KR zh_CN zh_TW zh_HK id_ID ms_MY vi_VN; do \
        I18NPATH=/mnt/i18n /sysroot/img/lib/ld-linux-x86-64.so.2 --library-path /sysroot/img/lib \
            /sysroot/img/bin/localedef --quiet --prefix=/sysroot/img -i "$loc" -f UTF-8 "${loc}.UTF-8" || true; \
    done; \
    rm /sysroot/img/usr; \
    test -s /sysroot/img/lib/locale/locale-archive

# libgcc_s e libstdc++: necessários para binários C++ (ICU, HarfBuzz, Mesa, LLVM, Cutefish) e Rust (fish, zram-generator, NVK)
RUN cp -L /usr/lib/x86_64-linux-gnu/libgcc_s.so.1 /sysroot/img/lib/libgcc_s.so.1 \
    && cp -L /usr/lib/x86_64-linux-gnu/libstdc++.so.6 /sysroot/img/lib/libstdc++.so.6

# Branding Lírio: ícones do sistema, papéis de parede extras, logo do fastfetch e arte-fonte
COPY lirio-linux-branding-pack/ /tmp/lirio-branding/
RUN set -eu; \
    R=/sysroot/img/Resources; \
    mkdir -p "$R/icons/hicolor" "$R/pixmaps" "$R/branding"; \
    cp -a /tmp/lirio-branding/icons/hicolor/. "$R/icons/hicolor/"; \
    cp -a /tmp/lirio-branding/system/pixmaps/. "$R/pixmaps/"; \
    cp -a /tmp/lirio-branding/svg "$R/branding/svg"; \
    cp -a /tmp/lirio-branding/system/plymouth "$R/branding/plymouth"; \
    cp -a /tmp/lirio-branding/system/gdm-sddm "$R/branding/login"; \
    cp -a /tmp/lirio-branding/system/web "$R/branding/web"; \
    install -Dm644 /tmp/lirio-branding/system/terminal/fastfetch-logo.txt "$R/branding/fastfetch-logo.txt"; \
    rm -rf /tmp/lirio-branding

# BusyBox + Instalador Rust TUI + sched_ext + hwinfo
COPY --from=busybox /out/bin/busybox /sysroot/img/bin/busybox
COPY --from=stage-lirio-install /lirio-install /sysroot/img/Binaries/lirio-install
COPY --from=stage-scx /scx/scx_lirio_turbo /sysroot/img/Binaries/scx_lirio_turbo
COPY --from=stage-scx /scx/scx_lirio_lowlat /sysroot/img/Binaries/scx_lirio_lowlat
COPY --from=stage-scx /scx/lirio-hwinfo /sysroot/img/Binaries/lirio-hwinfo

# Loja de aplicativos Lírio (Flatpak/Flathub + lirio-update) com ccache
COPY tools/lirio-appstore/ ./tools/lirio-appstore/
RUN --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    cmake -S tools/lirio-appstore -B tools/lirio-appstore/build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH=/build/out/stage/usr \
        -DCMAKE_C_FLAGS="-march=x86-64-v2 -O2 -isystem /build/out/stage/usr/include" \
        -DCMAKE_CXX_FLAGS="-march=x86-64-v2 -O2 -isystem /build/out/stage/usr/include/freetype2 -isystem /build/out/stage/usr/include/harfbuzz -idirafter /build/out/stage/usr/include" \
        -DCMAKE_EXE_LINKER_FLAGS="-fuse-ld=mold -L/build/out/stage/usr/lib -Wl,-rpath-link,/build/out/stage/usr/lib" \
        -DCMAKE_SHARED_LINKER_FLAGS="-fuse-ld=mold -L/build/out/stage/usr/lib -Wl,-rpath-link,/build/out/stage/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build tools/lirio-appstore/build -j"$(nproc)" \
    && strip --strip-unneeded tools/lirio-appstore/build/lirio-appstore \
    && install -Dm755 tools/lirio-appstore/build/lirio-appstore /sysroot/img/Binaries/lirio-appstore \
    && install -Dm644 tools/lirio-appstore/build/lirio-appstore.desktop /sysroot/img/Resources/applications/lirio-appstore.desktop \
    && install -Dm644 tools/lirio-appstore/icons/lirio-appstore.svg /sysroot/img/Resources/icons/hicolor/scalable/apps/lirio-appstore.svg \
    && for mo in tools/lirio-appstore/build/locale/*/lirio-appstore.mo; do \
         [ -f "$mo" ] || continue; \
         lang="$(basename "$(dirname "$mo")")"; \
         install -Dm644 "$mo" "/sysroot/img/Resources/locale/$lang/LC_MESSAGES/lirio-appstore.mo"; \
       done \
    && rm -rf tools/lirio-appstore/build

# Instalador gráfico Lírio (Cutefish Toolkit GUI -> backend lirio-install) com ccache
COPY tools/lirio-install-gui/ ./tools/lirio-install-gui/
RUN --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \
    cmake -S tools/lirio-install-gui -B tools/lirio-install-gui/build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH=/build/out/stage/usr \
        -DCMAKE_C_FLAGS="-march=x86-64-v2 -O2 -isystem /build/out/stage/usr/include" \
        -DCMAKE_CXX_FLAGS="-march=x86-64-v2 -O2 -isystem /build/out/stage/usr/include/freetype2 -isystem /build/out/stage/usr/include/harfbuzz -idirafter /build/out/stage/usr/include" \
        -DCMAKE_EXE_LINKER_FLAGS="-fuse-ld=mold -L/build/out/stage/usr/lib -Wl,-rpath-link,/build/out/stage/usr/lib" \
        -DCMAKE_SHARED_LINKER_FLAGS="-fuse-ld=mold -L/build/out/stage/usr/lib -Wl,-rpath-link,/build/out/stage/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build tools/lirio-install-gui/build -j"$(nproc)" \
    && strip --strip-unneeded tools/lirio-install-gui/build/lirio-install-gui \
    && install -Dm755 tools/lirio-install-gui/build/lirio-install-gui /sysroot/img/Binaries/lirio-install-gui \
    && install -Dm644 tools/lirio-install-gui/icons/lirio-install.svg /sysroot/img/Resources/icons/hicolor/scalable/apps/lirio-install.svg \
    && rm -rf tools/lirio-install-gui/build

# confere se algum binário/lib ficou sem dependência (falha o build e lista o que falta)
RUN set -e; L=/sysroot/img/Libraries; miss=0; \
    for f in /sysroot/img/Binaries/* /sysroot/img/Libraries/iwd/* /sysroot/img/Libraries/bluetooth/* /sysroot/img/Libraries/udisks2/* /sysroot/img/Libraries/upowerd /sysroot/img/Libraries/power-profiles-daemon /sysroot/img/Libraries/libvulkan_*.so /sysroot/img/Libraries/xdg-desktop-portal* /sysroot/img/Libraries/flatpak-* /sysroot/img/Libraries/systemd/system-generators/* /sysroot/img/Libraries/systemd/systemd /sysroot/img/Libraries/systemd/libsystemd-shared-*.so /sysroot/img/Libraries/libsystemd.so.0; do \
        [ -f "$f" ] && [ ! -L "$f" ] || continue; \
        head -c4 "$f" | grep -qa ELF || continue; \
        out=$($L/ld-linux-x86-64.so.2 --library-path "$L:$L/systemd" --list "$f" 2>&1 || true); \
        if echo "$out" | grep -q "not found"; then echo "FALTANDO em $f:"; echo "$out" | grep "not found"; miss=1; fi; \
    done; \
    [ "$miss" = 0 ]

# gera bancos MIME e .desktop (shared-mime-info + desktop-file-utils)
RUN mkdir -p /sysroot/img/Resources/applications \
    && printf '[Desktop Entry]\nType=Application\nName=Install Lírio Linux\nName[pt_BR]=Instalar o Lírio Linux\nName[es]=Instalar Lírio Linux\nName[fr]=Installer Lírio Linux\nName[de]=Lírio Linux installieren\nComment=Install Lírio Linux to disk\nComment[pt_BR]=Instalador em disco do Lírio Linux\nTryExec=/Data/.lirio-live-mode\nExec=/System/Binaries/lirio-install-gui\nIcon=lirio-install\nStartupWMClass=lirio-install\nTerminal=false\nCategories=System;\n' > /sysroot/img/Resources/applications/lirio-install.desktop \
    && /sysroot/img/lib/ld-linux-x86-64.so.2 --library-path /sysroot/img/lib \
       /sysroot/img/bin/update-mime-database /sysroot/img/Resources/mime \
    && /sysroot/img/lib/ld-linux-x86-64.so.2 --library-path /sysroot/img/lib \
       /sysroot/img/bin/update-desktop-database /sysroot/img/Resources/applications

# Docker Engine + Buildx + Distrobox
COPY --from=stage-docker /docker/Binaries/ /sysroot/img/Binaries/
COPY --from=stage-docker /docker/Libraries/ /sysroot/img/Libraries/

# NVIDIA userspace (GL/EGL/Vulkan/Wayland + NVENC/NVDEC + CUDA básico + firmwares GSP)
COPY --from=stage-nvidia /nvidia/Binaries/ /sysroot/img/Binaries/
COPY --from=stage-nvidia /nvidia/Libraries/ /sysroot/img/Libraries/
COPY --from=stage-nvidia /nvidia/Resources/ /sysroot/img/Resources/
RUN chmod 4755 /sysroot/img/Binaries/nvidia-modprobe

# Raven-Bromélia (runtime nativo de apps Windows sobre Wayland + Vulkan/DXVK/vkd3d-proton)
COPY --from=stage-raven /raven/Binaries/ /sysroot/img/Binaries/
COPY --from=stage-raven /raven/Libraries/ /sysroot/img/Libraries/

# Scripts, splash nativo e defaults do Lírio (no final para rebuilds em segundos)
COPY --from=stage-lirio-splash /out/lirio-splash /sysroot/img/Binaries/lirio-splash
COPY rootfs/bin/ /tmp/lirio-bin/
COPY rootfs/defaults/ /sysroot/img/Defaults/Config/
RUN --mount=type=cache,id=lirio-src,target=/cache \
    set -eu; \
    rt="/cache/appimage-type2-runtime-x86_64"; \
    ( flock 9; \
      if [ ! -s "$rt" ] || ! head -c4 "$rt" | grep -qa ELF; then \
          rm -f "$rt"; \
          tmp="$(mktemp "$rt.part.XXXXXX")"; \
          curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" \
              "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64" \
          && mv "$tmp" "$rt"; \
      fi ) 9>"$rt.lock"; \
    install -Dm755 "$rt" /sysroot/img/Resources/lirio/appimage-runtime-x86_64
ARG LIRIO_VERSION
RUN set -eu \
    && rm -rf /sysroot/img/Binaries/plymouth /sysroot/img/Binaries/plymouthd \
       /sysroot/img/Binaries/plymouth-set-default-theme \
       /sysroot/img/Libraries/libply*.so* /sysroot/img/Libraries/plymouth \
       /sysroot/img/Resources/plymouth \
       /sysroot/img/Libraries/systemd/system/plymouth-*.service \
       /sysroot/img/Libraries/systemd/system/*.wants/plymouth-*.service \
       /sysroot/img/Libraries/systemd/system/systemd-ask-password-plymouth.* \
       /sysroot/img/Libraries/systemd/system/*.wants/systemd-ask-password-plymouth.* \
    && ln -sfn lirio-splash /sysroot/img/Binaries/plymouth \
    && install -m755 /tmp/lirio-bin/* /sysroot/img/Binaries/ \
    && rm -rf /tmp/lirio-bin \
    && ls -1 /build/out/pkgs/*.tar.zst 2>/dev/null | xargs -r -n1 basename | sed 's/\.tar\.zst$//' | grep -v '^plymouth-' | sort -u > /sysroot/img/Resources/lirio-packages.txt \
    && mkdir -p /sysroot/img/Defaults/Config/ssl/certs \
       /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants \
       /sysroot/img/Defaults/Config/systemd/system/graphical.target.wants \
       /sysroot/img/Defaults/Config/systemd/system/sockets.target.wants \
       /sysroot/img/Defaults/Config/systemd/system/sysinit.target.wants \
       /sysroot/img/Defaults/Config/systemd/system/poweroff.target.wants \
       /sysroot/img/Defaults/Config/systemd/system/reboot.target.wants \
       /sysroot/img/Defaults/Config/systemd/system/halt.target.wants \
       /sysroot/img/Defaults/Config/systemd/system/systemd-suspend.service.requires \
       /sysroot/img/Defaults/Config/systemd/system/systemd-hibernate.service.requires \
       /sysroot/img/Defaults/Config/systemd/user/default.target.wants \
       /sysroot/img/Resources/polkit-1/actions \
       /sysroot/img/Resources/xdg-desktop-portal \
    && if [ -f /sysroot/img/Defaults/Config/applications/raven-lirio.desktop ]; then \
         install -m644 /sysroot/img/Defaults/Config/applications/raven-lirio.desktop /sysroot/img/Resources/applications/raven-lirio.desktop; \
         /sysroot/img/lib/ld-linux-x86-64.so.2 --library-path /sysroot/img/lib /sysroot/img/bin/update-desktop-database /sysroot/img/Resources/applications; \
       fi \
    && for pol in /sysroot/img/Defaults/Config/polkit-1/actions/*.policy; do \
         [ -f "$pol" ] && install -m644 "$pol" "/sysroot/img/Resources/polkit-1/actions/$(basename "$pol")"; \
       done \
    && printf '[preferred]\ndefault=cutefish\n' > /sysroot/img/Resources/xdg-desktop-portal/portals.conf \
    && cp -L /etc/ssl/certs/ca-certificates.crt /sysroot/img/Defaults/Config/ssl/certs/ca-certificates.crt \
    && chmod 0440 /sysroot/img/Defaults/Config/sudoers.d/10-wheel \
    && chmod 0755 /sysroot/img/Defaults/Config/NetworkManager/dispatcher.d/90-lirio-nvidia-flatpak \
    && ln -sfn /System/Libraries/systemd/system/NetworkManager-dispatcher.service /sysroot/img/Defaults/Config/systemd/system/dbus-org.freedesktop.nm-dispatcher.service \
    && ln -sfn ../lirio-flathub-setup.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/lirio-flathub-setup.service \
    && ln -sfn ../lirio-nvidia-flatpak.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/lirio-nvidia-flatpak.service \
    && ln -sfn ../lirio-boot-confirm.service /sysroot/img/Defaults/Config/systemd/system/graphical.target.wants/lirio-boot-confirm.service \
    && ln -sfn ../lirio-automount.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/lirio-automount.service \
    && ln -sfn ../lirio-user-avatars.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/lirio-user-avatars.service \
    && ln -sfn ../lirio-user-defaults.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/lirio-user-defaults.service \
    && ln -sfn ../lirio-hwinfo.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/lirio-hwinfo.service \
    && ln -sfn ../lirio-scheduler.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/lirio-scheduler.service \
    && ln -sfn ../accounts-daemon.service /sysroot/img/Defaults/Config/systemd/system/multi-user.target.wants/accounts-daemon.service \
    && ln -sfn ../docker.socket /sysroot/img/Defaults/Config/systemd/system/sockets.target.wants/docker.socket \
    && ln -sfn ../nftables.service /sysroot/img/Defaults/Config/systemd/system/sysinit.target.wants/nftables.service \
    && ln -sfn ../lirio-mem-tuning.service /sysroot/img/Defaults/Config/systemd/system/sysinit.target.wants/lirio-mem-tuning.service \
    && ln -sfn lirio-splash-start.service /sysroot/img/Defaults/Config/systemd/system/plymouth-start.service \
    && ln -sfn lirio-splash-quit.service /sysroot/img/Defaults/Config/systemd/system/plymouth-quit.service \
    && ln -sfn lirio-splash-quit.service /sysroot/img/Defaults/Config/systemd/system/plymouth-quit-wait.service \
    && ln -sfn ../lirio-splash-start.service /sysroot/img/Defaults/Config/systemd/system/sysinit.target.wants/lirio-splash-start.service \
    && ln -sfn ../lirio-splash-progress.service /sysroot/img/Defaults/Config/systemd/system/sysinit.target.wants/lirio-splash-progress.service \
    && ln -sfn ../lirio-splash-poweroff.service /sysroot/img/Defaults/Config/systemd/system/poweroff.target.wants/lirio-splash-poweroff.service \
    && ln -sfn ../lirio-splash-reboot.service /sysroot/img/Defaults/Config/systemd/system/reboot.target.wants/lirio-splash-reboot.service \
    && ln -sfn ../lirio-splash-halt.service /sysroot/img/Defaults/Config/systemd/system/halt.target.wants/lirio-splash-halt.service \
    && ln -sfn /System/Libraries/systemd/system/nvidia-suspend.service /sysroot/img/Defaults/Config/systemd/system/systemd-suspend.service.requires/nvidia-suspend.service \
    && ln -sfn /System/Libraries/systemd/system/nvidia-resume.service /sysroot/img/Defaults/Config/systemd/system/systemd-suspend.service.requires/nvidia-resume.service \
    && ln -sfn /System/Libraries/systemd/system/nvidia-hibernate.service /sysroot/img/Defaults/Config/systemd/system/systemd-hibernate.service.requires/nvidia-hibernate.service \
    && ln -sfn /System/Libraries/systemd/system/nvidia-resume.service /sysroot/img/Defaults/Config/systemd/system/systemd-hibernate.service.requires/nvidia-resume.service \
    && ln -sfn ../lirio-theme-sync.service /sysroot/img/Defaults/Config/systemd/user/default.target.wants/lirio-theme-sync.service \
    && HASH=$(openssl passwd -6 1234) \
    && echo "lirio" > /sysroot/img/Defaults/Config/hostname \
    && printf "/System/Binaries/fish\n/System/Binaries/bash\n/System/bin/fish\n/System/bin/bash\n/usr/bin/fish\n/usr/bin/bash\n/bin/fish\n/bin/bash\n/bin/sh\n" > /sysroot/img/Defaults/Config/shells \
    && printf "root:x:0:0:root:/Users/root:/System/bin/fish\nlp:x:7:7:Printing daemon:/var/spool/cups:/System/bin/false\nguest:x:1000:100:Guest:/Users/guest:/System/bin/fish\nsshd:x:74:74:Privilege-separated SSH:/var/empty:/System/bin/false\nmessagebus:x:81:81:D-Bus:/:/System/bin/false\npolkitd:x:102:102:PolicyKit Daemon:/:/System/bin/false\nflatpak:x:108:108:Flatpak system helper:/:/System/bin/false\ncutefish-greeter:x:995:995:Cutefish Greeter:/var/lib/cutefish-greeter:/System/bin/false\nsystemd-timesync:x:996:996:systemd Time Synchronization:/:/System/bin/false\nsystemd-resolve:x:997:997:systemd Resolver:/:/System/bin/false\nsystemd-network:x:998:998:systemd Network Management:/:/System/bin/false\n" > /sysroot/img/Defaults/Config/passwd \
    && printf "root:x:0:\ntty:x:5:\ndisk:x:6:\nutmp:x:22:\nlp:x:7:\nkmem:x:9:\nwheel:x:10:guest\ncdrom:x:11:\ndialout:x:18:\ntape:x:26:\naudio:x:29:guest\nvideo:x:44:guest,cutefish-greeter\nsshd:x:74:\nmessagebus:x:81:\nusers:x:100:\npolkitd:x:102:\ninput:x:104:guest,cutefish-greeter\nkvm:x:105:guest\nrender:x:106:guest,cutefish-greeter\nsgx:x:107:\nflatpak:x:108:\ndocker:x:109:guest\nclock:x:111:\nsystemd-journal:x:190:guest\ncutefish-greeter:x:995:\nsystemd-timesync:x:996:\nsystemd-resolve:x:997:\nsystemd-network:x:998:\n" > /sysroot/img/Defaults/Config/group \
    && printf "root:%s:19700:0:99999:7:::\nguest::19700:0:99999:7:::\ncutefish-greeter:!:19700:0:99999:7:::\n" "$HASH" > /sysroot/img/Defaults/Config/shadow \
    && chmod 600 /sysroot/img/Defaults/Config/shadow \
    && printf 'NAME="Lírio Linux"\nID=lirio\nVERSION_ID="%s"\nPRETTY_NAME="Lírio Linux %s"\n' "$LIRIO_VERSION" "$LIRIO_VERSION" > /sysroot/img/Defaults/Config/os-release

ARG EROFS_ZSTD_LEVEL=1
RUN WORKERS=$(mkfs.erofs --help 2>&1 | grep -q -- '--workers' && echo "--workers=$(nproc)" || true) \
    && mkfs.erofs $WORKERS -zzstd,${EROFS_ZSTD_LEVEL} -C 65536 /system.erofs /sysroot/img

# --- STAGE 6A-2: Initramfs final (BusyBox + lirio-splash estático + microcode Intel/AMD) ---
FROM builder AS initramfs
WORKDIR /initrd
COPY --from=initramfs-ucode /ucode.cpio /ucode.cpio
COPY --from=busybox /out ./
COPY --from=stage-lirio-splash /out/lirio-splash ./bin/lirio-splash
COPY initramfs/init ./init
RUN set -eu; \
    chmod +x ./init; \
    mkdir -p proc sys dev run newroot mnt/persist_cfg; \
    find . -print0 | cpio --null -ov --format=newc | gzip -9 > /initramfs-main.cpio.gz; \
    cat /ucode.cpio /initramfs-main.cpio.gz > /initramfs.cpio.gz; \
    rm -f /ucode.cpio /initramfs-main.cpio.gz

# --- STAGE 6: Exporta os artefatos para ./out ---
FROM scratch AS export
COPY --from=kernel /bzImage /bzImage
COPY --from=initramfs /initramfs.cpio.gz /initramfs.cpio.gz
COPY --from=system-erofs /system.erofs /system.erofs

# --- STAGE 6B: Flatpak Seed (Flathub configurado + overrides de tema) ---
FROM builder AS flatpak-seed
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends flatpak
RUN mkdir -p /flatpak-seed \
    && FLATPAK_SYSTEM_DIR=/flatpak-seed flatpak remote-add --if-not-exists --system flathub https://dl.flathub.org/repo/flathub.flatpakrepo \
    && FLATPAK_SYSTEM_DIR=/flatpak-seed flatpak config --system --set languages "en;pt;es;fr;de;it;nl;pl;cs;sv;tr;ru;uk;ar;ja;ko;zh;id;ms;vi;fi;hu" \
    && FLATPAK_SYSTEM_DIR=/flatpak-seed flatpak update --system --noninteractive --appstream \
    && rm -rf /flatpak-seed/repo/tmp/*
RUN FLATPAK_SYSTEM_DIR=/flatpak-seed flatpak override --system \
         --filesystem=xdg-config/gtk-3.0:ro --filesystem=xdg-config/gtk-4.0:ro \
         --filesystem=xdg-config/qt5ct:ro --filesystem=xdg-config/qt6ct:ro \
         --filesystem=xdg-config/kdeglobals:ro \
         --filesystem=xdg-config/glib-2.0 \
         --env=GSETTINGS_BACKEND=keyfile \
         --env=QT_QPA_PLATFORMTHEME=kde \
         --env=DESKTOP_SESSION=plasma \
         --env=XDG_DATA_DIRS=/app/share:/usr/share:/run/host/share \
         --env=__GL_SHADER_DISK_CACHE=1 \
         --env=__GL_SHADER_DISK_CACHE_SIZE=32212254720 \
         --env=MESA_SHADER_CACHE_MAX_SIZE=30G \
    && WORKERS=$(mkfs.erofs --help 2>&1 | grep -q -- '--workers' && echo "--workers=$(nproc)" || true) \
    && mkfs.erofs $WORKERS -zlzma,6 -C 65536 /flatpak-seed.erofs /flatpak-seed

# --- STAGE 6C: AppImage Seed (Helium Browser pré-instalado para todos os usuários em /Apps/appimage) ---
FROM builder AS appimage-seed
ARG HELIUM_VER
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
    curl ca-certificates desktop-file-utils libglib2.0-bin \
    libgtk-3-0t64 libgtk-3-common libnss3 libnspr4 libcups2t64 \
    libatk1.0-0t64 libatk-bridge2.0-0t64 libatspi2.0-0t64 \
    libasound2t64 libxcomposite1 libxdamage1 libxrandr2 libxi6 libxinerama1 \
    libsqlite3-0 libglx0 libgbm1 \
    libpango-1.0-0 libcairo2 libcairo-gobject2 libepoxy0 libcloudproviders0
RUN --mount=type=cache,id=lirio-src,target=/cache \
    --mount=type=tmpfs,target=/tmp \
    set -eu \
    && mkdir -p /appimage-seed/apps /appimage-seed/meta \
                /appimage-seed/deps/lib /appimage-seed/deps/cache /appimage-seed/deps/share/glib-2.0/schemas \
                /appimage-seed/exports/share/applications \
                /appimage-seed/exports/share/icons/hicolor/256x256/apps \
                /appimage-seed/exports/share/icons/hicolor/scalable/apps \
    && HELIUM_URL="https://github.com/imputnet/helium-linux/releases/download/${HELIUM_VER}/helium-${HELIUM_VER}-x86_64.AppImage" \
    && hc="/cache/helium-${HELIUM_VER}-x86_64.AppImage" \
    && ( flock 9; \
         if [ ! -s "$hc" ] || ! head -c4 "$hc" | grep -qa ELF; then \
             rm -f "$hc"; \
             tmp="$(mktemp "$hc.part.XXXXXX")"; \
             curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$tmp" "$HELIUM_URL" \
             && mv "$tmp" "$hc"; \
         fi ) 9>"$hc.lock" \
    && install -m755 "$hc" /appimage-seed/apps/helium.AppImage \
    && HELIUM_SIZE=$(stat -c%s /appimage-seed/apps/helium.AppImage) \
    && mkdir -p /tmp/helium-ext && cd /tmp/helium-ext \
    && APPIMAGE_EXTRACT_AND_RUN=1 /appimage-seed/apps/helium.AppImage --appimage-extract '*.svg' >/dev/null 2>&1 || true \
    && APPIMAGE_EXTRACT_AND_RUN=1 /appimage-seed/apps/helium.AppImage --appimage-extract 'usr/share/icons/hicolor/scalable/apps/*.svg' >/dev/null 2>&1 || true \
    && APPIMAGE_EXTRACT_AND_RUN=1 /appimage-seed/apps/helium.AppImage --appimage-extract '*.png' >/dev/null 2>&1 || true \
    && APPIMAGE_EXTRACT_AND_RUN=1 /appimage-seed/apps/helium.AppImage --appimage-extract 'usr/share/icons/hicolor/*/apps/*.png' >/dev/null 2>&1 || true \
    && ICON_SVG=$(find /tmp/helium-ext/squashfs-root -type f -name '*.svg' 2>/dev/null | head -n 1 || true) \
    && ICON_PNG=$(find /tmp/helium-ext/squashfs-root -type f -name '*.png' -printf '%s %p\n' 2>/dev/null | sort -rn | awk 'NR==1{print $2}' || true) \
    && if [ -n "$ICON_SVG" ]; then \
         cp -L "$ICON_SVG" /appimage-seed/exports/share/icons/hicolor/scalable/apps/lirio-appimage-helium.svg; \
         HELIUM_ICON="/Apps/appimage/exports/share/icons/hicolor/scalable/apps/lirio-appimage-helium.svg"; \
       else \
         if [ -n "$ICON_PNG" ]; then cp -L "$ICON_PNG" /appimage-seed/exports/share/icons/hicolor/256x256/apps/lirio-appimage-helium.png; fi; \
         HELIUM_ICON="/Apps/appimage/exports/share/icons/hicolor/256x256/apps/lirio-appimage-helium.png"; \
       fi \
    && rm -rf /tmp/helium-ext \
    && for pkg in libgtk-3-0t64 libnss3 libnspr4 libcups2t64 libatk1.0-0t64 libatk-bridge2.0-0t64 \
                  libatspi2.0-0t64 libcairo2 libcairo-gobject2 libepoxy0 libcloudproviders0 \
                  libdatrie1 libthai0 libpango-1.0-0 libpangocairo-1.0-0 libpangoft2-1.0-0 \
                  libavahi-client3 libavahi-common3 libgnutls30t64 libgssapi-krb5-2 libkrb5-3 \
                  libk5crypto3 libkrb5support0 libkeyutils1 libcom-err2 libtasn1-6 libhogweed6t64 \
                  libnettle8t64 libp11-kit0 libidn2-0 libunistring5 libgmp10 \
                  libxcomposite1 libxdamage1 libxrandr2 libxi6 libxinerama1 \
                  libsqlite3-0 libasound2t64 libglx0; do \
         dpkg -L "$pkg" 2>/dev/null | grep -E '^/usr/lib/x86_64-linux-gnu/.*\.so' | while read -r f; do \
           cp -a "$f" /appimage-seed/deps/lib/ 2>/dev/null || true; \
         done; \
       done \
    && cp -a /usr/share/glib-2.0/schemas/*.xml /appimage-seed/deps/share/glib-2.0/schemas/ 2>/dev/null || true \
    && glib-compile-schemas /appimage-seed/deps/share/glib-2.0/schemas/ 2>/dev/null || true \
    && printf '[Desktop Entry]\nType=Application\nName=Helium\nGenericName=Web Browser\nGenericName[pt_BR]=Navegador da Internet\nComment=Access the Internet\nComment[pt_BR]=Acessar a internet\nExec=env LD_LIBRARY_PATH="/Apps/appimage/deps/lib" GSETTINGS_SCHEMA_DIR="/Apps/appimage/deps/share/glib-2.0/schemas" "/Apps/appimage/apps/helium.AppImage" %%U\nTryExec=/Apps/appimage/apps/helium.AppImage\nIcon=%s\nStartupWMClass=helium\nStartupNotify=true\nTerminal=false\nCategories=Network;WebBrowser;\nMimeType=application/pdf;application/xhtml+xml;application/xml;image/gif;image/jpeg;image/png;image/webp;text/html;text/xml;x-scheme-handler/http;x-scheme-handler/https;\nActions=new-window;new-private-window;\nX-Lirio-AppImage=true\n\n[Desktop Action new-window]\nName=New Window\nName[pt_BR]=Nova janela\nExec=env LD_LIBRARY_PATH="/Apps/appimage/deps/lib" GSETTINGS_SCHEMA_DIR="/Apps/appimage/deps/share/glib-2.0/schemas" "/Apps/appimage/apps/helium.AppImage"\n\n[Desktop Action new-private-window]\nName=New Incognito Window\nName[pt_BR]=Nova janela anônima\nExec=env LD_LIBRARY_PATH="/Apps/appimage/deps/lib" GSETTINGS_SCHEMA_DIR="/Apps/appimage/deps/share/glib-2.0/schemas" "/Apps/appimage/apps/helium.AppImage" --incognito\n' \
         "$HELIUM_ICON" > /appimage-seed/exports/share/applications/lirio-appimage-helium.desktop \
    && update-desktop-database /appimage-seed/exports/share/applications 2>/dev/null || true \
    && printf 'id=appimage:helium\nslug=helium\nname=Helium\nsummary=Acessar a internet\nversion=%s\nexec_path=/Apps/appimage/apps/helium.AppImage\nicon_path=%s\ndesktop_path=/Apps/appimage/exports/share/applications/lirio-appimage-helium.desktop\nupd_info=gh-releases-zsync|imputnet|helium-linux|latest|helium-*-x86_64.AppImage.zsync\nupdate_url=\nrelease_tag=%s\netag=\nlast_modified=\nsize_bytes=%s\nconverted_fuse3=0\nextract_and_run=0\n' \
         "$HELIUM_VER" "$HELIUM_ICON" "$HELIUM_VER" "$HELIUM_SIZE" > /appimage-seed/meta/helium.conf \
    && WORKERS=$(mkfs.erofs --help 2>&1 | grep -q -- '--workers' && echo "--workers=$(nproc)" || true) \
    && mkfs.erofs $WORKERS -zlzma,6 -C 65536 /appimage-seed.erofs /appimage-seed

# --- STAGE 7: Live ISO UEFI (Ventoy / Rufus / Etcher / VM, sem precisar de sudo) ---
FROM builder AS live-iso
ARG LIRIO_VERSION
RUN --mount=type=cache,id=lirio-apt-cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=lirio-apt-lists,target=/var/lib/apt/lists,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
    xorriso mtools dosfstools systemd-boot-efi
WORKDIR /iso-work
COPY --from=kernel /bzImage ./iso/vmlinuz
COPY --from=initramfs /initramfs.cpio.gz ./iso/initramfs.img
COPY --from=system-erofs /system.erofs ./iso/system.erofs
COPY --from=flatpak-seed /flatpak-seed.erofs ./iso/flatpak-seed.erofs
COPY --from=appimage-seed /appimage-seed.erofs ./iso/appimage-seed.erofs
RUN mkdir -p iso/EFI/BOOT iso/loader/entries \
    && cp /usr/lib/systemd/boot/efi/systemd-bootx64.efi iso/EFI/BOOT/BOOTX64.EFI \
    && printf 'default lirio-live.conf\ntimeout 3\nconsole-mode auto\n' > iso/loader/loader.conf \
    && printf 'title   Lirio Linux %s (Live)\nlinux   /vmlinuz\ninitrd  /initramfs.img\noptions lirio.live=1 console=tty0 quiet loglevel=3 splash vt.global_cursor_default=0 nvidia-drm.modeset=1 nvidia-drm.fbdev=1 nouveau.atomic=1 nouveau.config=NvGspRm=1 selinux=0 systemd.gpt_auto=0\n' "$LIRIO_VERSION" > iso/loader/entries/lirio-live.conf \
    && printf 'title   Lirio Linux %s (Live - Safe/Software)\nlinux   /vmlinuz\ninitrd  /initramfs.img\noptions lirio.live=1 console=tty0 modprobe.blacklist=nouveau,nvidia,nvidia_drm,nvidia_modeset,nvidia_uvm selinux=0 systemd.gpt_auto=0\n' "$LIRIO_VERSION" > iso/loader/entries/lirio-live-safe.conf \
    && printf 'title   Lirio Linux %s (Live - Serial)\nlinux   /vmlinuz\ninitrd  /initramfs.img\noptions lirio.live=1 console=ttyS0 console=tty0 selinux=0 systemd.gpt_auto=0\n' "$LIRIO_VERSION" > iso/loader/entries/lirio-live-debug.conf \
    && dd if=/dev/zero of=iso/efiboot.img bs=1M count=48 \
    && mkfs.vfat -F 32 -n LIRIO_EFI iso/efiboot.img \
    && mmd -i iso/efiboot.img ::/EFI ::/EFI/BOOT ::/loader ::/loader/entries \
    && mcopy -i iso/efiboot.img iso/EFI/BOOT/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI \
    && mcopy -i iso/efiboot.img iso/vmlinuz ::/vmlinuz \
    && mcopy -i iso/efiboot.img iso/initramfs.img ::/initramfs.img \
    && mcopy -i iso/efiboot.img iso/loader/loader.conf ::/loader/loader.conf \
    && mcopy -i iso/efiboot.img iso/loader/entries/lirio-live.conf ::/loader/entries/lirio-live.conf \
    && mcopy -i iso/efiboot.img iso/loader/entries/lirio-live-safe.conf ::/loader/entries/lirio-live-safe.conf \
    && mcopy -i iso/efiboot.img iso/loader/entries/lirio-live-debug.conf ::/loader/entries/lirio-live-debug.conf \
    && xorriso -as mkisofs \
        -iso-level 3 \
        -volid "LIRIO_LIVE" \
        -e efiboot.img \
        -no-emul-boot \
        -isohybrid-gpt-basdat \
        -o /lirio-live.iso \
        iso

FROM scratch AS export-iso
COPY --from=live-iso /lirio-live.iso /lirio-live.iso
