#!/usr/bin/env bash
# Empacota out/ em out/release/ com manifest.env (versão + SHA-256) e
# assinatura Ed25519 (manifest.env.sig) pronta para lirio-update ou GitHub Releases.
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

# Assinatura criptográfica Ed25519 (OpenSSL nativo)
TMP_KEY=""
cleanup() { [ -z "$TMP_KEY" ] || rm -f "$TMP_KEY"; }
trap cleanup EXIT

SIGN_KEY_PATH=""
if [ -n "${LIRIO_SIGNING_KEY:-}" ]; then
    case "$LIRIO_SIGNING_KEY" in
        *"-----BEGIN"*)
            TMP_KEY="$(mktemp)"
            chmod 600 "$TMP_KEY"
            printf '%s\n' "$LIRIO_SIGNING_KEY" > "$TMP_KEY"
            SIGN_KEY_PATH="$TMP_KEY"
            ;;
        *)
            [ -r "$LIRIO_SIGNING_KEY" ] || { echo "Erro: LIRIO_SIGNING_KEY não legível: $LIRIO_SIGNING_KEY" >&2; exit 1; }
            SIGN_KEY_PATH="$LIRIO_SIGNING_KEY"
            ;;
    esac
elif [ -r "${HOME:-/root}/.config/lirio/release-signing.key" ]; then
    SIGN_KEY_PATH="${HOME:-/root}/.config/lirio/release-signing.key"
fi

if [ -n "$SIGN_KEY_PATH" ]; then
    openssl pkeyutl -sign -inkey "$SIGN_KEY_PATH" -rawin \
        -in "$REL_DIR/manifest.env" -out "$REL_DIR/manifest.env.sig"
    # Auto-verificação contra as chaves públicas embarcadas no sistema
    verified=0
    for pub in rootfs/defaults/lirio-release.d/*.pub; do
        [ -f "$pub" ] || continue
        if openssl pkeyutl -verify -pubin -inkey "$pub" -rawin \
            -in "$REL_DIR/manifest.env" -sigfile "$REL_DIR/manifest.env.sig" >/dev/null 2>&1; then
            echo ">>> Assinatura Ed25519 gerada e verificada contra $(basename "$pub")."
            verified=1
            break
        fi
    done
    if [ "$verified" -ne 1 ]; then
        echo "Erro: a assinatura gerada NÃO corresponde a nenhuma chave pública em rootfs/defaults/lirio-release.d/!" >&2
        rm -f "$REL_DIR/manifest.env.sig"
        exit 1
    fi
elif [ "${LIRIO_REQUIRE_SIG:-0}" = "1" ]; then
    echo "Erro: LIRIO_REQUIRE_SIG=1, mas nenhuma chave privada Ed25519 foi encontrada." >&2
    echo "Defina LIRIO_SIGNING_KEY ou coloque a chave em ~/.config/lirio/release-signing.key." >&2
    exit 1
else
    echo "AVISO: chave privada Ed25519 não encontrada — manifest.env gerado SEM assinatura." >&2
    echo "       Para instalar localmente sem chave, use: sudo lirio-update apply --from ./out/release --allow-unsigned --force" >&2
fi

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
