#!/usr/bin/env bash
set -euo pipefail

RECIPE="${1:?Uso: $0 packages/<camada>/<pacote>/pkg.sh}"
ROOT_DIR="$(pwd)"
SRC_CACHE="$ROOT_DIR/out/src"
PKG_OUT="$ROOT_DIR/out/pkgs"
STAGE_DIR="${STAGE_DIR:-$ROOT_DIR/out/stage}"
mkdir -p "$SRC_CACHE" "$PKG_OUT" "$STAGE_DIR/usr/include" "$STAGE_DIR/usr/lib"

# Caminho fixo em /tmp (montado em tmpfs na maioria dos pacotes) para maximizar
# cache hits do ccache (CCACHE_BASEDIR=/tmp/lirio-work + CCACHE_NOHASHDIR=1).
WORK_DIR="/tmp/lirio-work"
rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
trap 'rm -rf "$WORK_DIR"' EXIT

source "$RECIPE"

# glibc instala libc.so/libm.so como "linker scripts" com caminhos absolutos
# (/usr/lib/libc.so.6). Deixa só o nome do arquivo, para o ld achar via -L.
fix_stage_scripts() {
    local f
    for f in "$STAGE_DIR"/usr/lib/*.so "$STAGE_DIR"/usr/lib/*.a; do
        [ -f "$f" ] && [ ! -L "$f" ] || continue
        if head -c 64 "$f" | grep -q "GNU ld script"; then
            sed -i 's#/usr/lib/##g' "$f"
        fi
    done
    return 0
}

fix_pc_paths() {
    local pc
    for pc in "$STAGE_DIR"/usr/lib/pkgconfig/*.pc; do
        [ -f "$pc" ] || continue
        sed -i "s|^prefix=.*|prefix=$STAGE_DIR/usr|" "$pc"
        sed -i "s|^includedir=.*|includedir=$STAGE_DIR/usr/include|" "$pc"
        sed -i "s|^libdir=.*|libdir=$STAGE_DIR/usr/lib|" "$pc"
    done
}

ARCHIVE="$SRC_CACHE/${PKG_NAME}-${PKG_VER}.tar.${PKG_EXT:-xz}"
PKG_FILE="$PKG_OUT/${PKG_NAME}-${PKG_VER}.tar.zst"

if [ -n "${PKG_LOCAL_SRC:-}" ]; then
    echo ">>> [LOCAL] $PKG_NAME ($PKG_LOCAL_SRC)..."
    mkdir -p "$WORK_DIR/src" "$WORK_DIR/dest"
    cp -a "$ROOT_DIR/$PKG_LOCAL_SRC/." "$WORK_DIR/src/"
else
    if [ -f "$PKG_FILE" ]; then
        echo ">>> [CACHE] $PKG_FILE já existe."
        tar -I 'zstd -d -T0' -xf "$PKG_FILE" -C "$STAGE_DIR"
        fix_pc_paths
        exit 0
    fi

    echo ">>> [BAIXANDO] $PKG_NAME $PKG_VER..."
    if [ ! -s "$ARCHIVE" ]; then
        curl -fsSL --http1.1 --retry 5 --retry-delay 3 -o "$ARCHIVE.part.$$" "$PKG_URL"
        mv "$ARCHIVE.part.$$" "$ARCHIVE"
    fi

    echo ">>> [EXTRAINDO] $PKG_NAME..."
    mkdir -p "$WORK_DIR/src" "$WORK_DIR/dest"
    tar -xf "$ARCHIVE" -C "$WORK_DIR/src" --strip-components=1
fi

fix_pc_paths

fix_stage_scripts  # antes de compilar
echo ">>> [COMPILANDO] $PKG_NAME..."
export DESTDIR="$WORK_DIR/dest"
export STAGE_DIR
export MAKEFLAGS="-j$(nproc)"
export CFLAGS="-march=x86-64-v2 -O2"
export CXXFLAGS="$CFLAGS"
if [ -n "${PKG_LOCAL_SRC:-}" ] && command -v mold >/dev/null 2>&1; then
    export LDFLAGS="-fuse-ld=mold"
fi
export PKG_CONFIG_PATH="$STAGE_DIR/usr/lib/pkgconfig:$STAGE_DIR/usr/share/pkgconfig"
export PKG_CONFIG_LIBDIR="$STAGE_DIR/usr/lib/pkgconfig:$STAGE_DIR/usr/share/pkgconfig"
export FORCE_UNSAFE_CONFIGURE=1
(cd "$WORK_DIR/src" && build)

echo ">>> [EMPACOTANDO] $PKG_FILE..."
tar -C "$WORK_DIR/dest" -I 'zstd -T0 --fast=3' -cf "$PKG_FILE" .
cp -a "$WORK_DIR/dest/." "$STAGE_DIR/"
fix_pc_paths
echo ">>> [OK] $PKG_FILE"
