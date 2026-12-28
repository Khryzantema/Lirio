#!/usr/bin/env bash
# Empacota out/ em out/release/ com manifest.env (versão + SHA-256) pronto para lirio-update ou GitHub Releases.
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION="${1:-}"
if [ -z "$VERSION" ]; then
    VERSION="$(awk -F= '/^VERSION_ID=/{gsub(/"/,"",$2); print $2}' rootfs/defaults/os-release)"
fi
[ -n "$VERSION" ] || { echo "Uso: $0 <versao>"; exit 1; }

if [[ ! "$VERSION" =~ ^[0-9A-Za-z._+-]+$ ]]; then
    echo "Erro: versão inválida '$VERSION'."
    exit 1
fi

for f in out/system.erofs out/bzImage out/initramfs.cpio.gz; do
    [ -f "$f" ] || { echo "Erro: $f não encontrado. Rode 'just build-artifacts' primeiro."; exit 1; }
done

REL_DIR="out/release"
rm -rf "$REL_DIR"
mkdir -p "$REL_DIR"

cp --reflink=auto out/system.erofs out/bzImage out/initramfs.cpio.gz "$REL_DIR/"

SHA_SYS="$(sha256sum "$REL_DIR/system.erofs" | awk '{print $1}')"
SHA_KRN="$(sha256sum "$REL_DIR/bzImage" | awk '{print $1}')"
SHA_INI="$(sha256sum "$REL_DIR/initramfs.cpio.gz" | awk '{print $1}')"
SIZE_SYS="$(stat -c %s "$REL_DIR/system.erofs")"
NVIDIA_VER="${NVIDIA_VERSION:-$(awk -F= '/^ARG NVIDIA_VER=/{print $2; exit}' Containerfile.in 2>/dev/null || true)}"

cat > "$REL_DIR/manifest.env" <<EOF
VERSION="${VERSION}"
SIZE_SYSTEM="${SIZE_SYS}"
SHA256_SYSTEM="${SHA_SYS}"
SHA256_KERNEL="${SHA_KRN}"
SHA256_INITRAMFS="${SHA_INI}"
${NVIDIA_VER:+NVIDIA_VERSION="${NVIDIA_VER}"}
EOF

# Verifica limite de 2 GiB (2048 MiB) por arquivo do GitHub Releases
MAX_BYTES=$((2000 * 1024 * 1024))
for artifact in "$REL_DIR/system.erofs" out/lirio-live.iso; do
    if [ -f "$artifact" ]; then
        sz="$(stat -c %s "$artifact")"
        mb=$((sz / 1024 / 1024))
        echo ">>> Tamanho de $(basename "$artifact"): ${mb} MiB"
        if [ "$sz" -gt "$MAX_BYTES" ]; then
            echo "AVISO: $(basename "$artifact") (${mb} MiB) está próximo ou acima do limite de 2 GiB do GitHub Releases!" >&2
        fi
    fi
done

echo ">>> Release ${VERSION} gerada em ${REL_DIR}/:"
cat "$REL_DIR/manifest.env"
