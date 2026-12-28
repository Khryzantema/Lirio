#!/usr/bin/env bash
# Atualiza a versão do Lírio Linux em todos os arquivos de uma só vez e regenera o Containerfile.
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION="${1:-}"
VERSION="${VERSION#v}"
if [ -z "$VERSION" ]; then
    echo "Uso: $0 <versao>  (ex.: $0 0.6.2)" >&2
    exit 1
fi

if [[ ! "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+([.-][0-9A-Za-z]+)*$ ]]; then
    echo "Erro: versão inválida '$VERSION' (use formato semver, ex.: 0.6.2)." >&2
    exit 1
fi

# 1. rootfs/defaults/os-release
sed -i \
    -e "s|^VERSION_ID=.*|VERSION_ID=\"${VERSION}\"|" \
    -e "s|^PRETTY_NAME=.*|PRETTY_NAME=\"Lírio Linux ${VERSION}\"|" \
    rootfs/defaults/os-release

# 2. Containerfile.in (ARG LIRIO_VERSION em todos os stages)
sed -i "s|^ARG LIRIO_VERSION=.*|ARG LIRIO_VERSION=${VERSION}|g" Containerfile.in

# 3. tools/lirio-install/Cargo.toml (opcional, mantém sincronizado)
if [ -f tools/lirio-install/Cargo.toml ]; then
    sed -i "0,/^version = /s|^version = \".*\"|version = \"${VERSION}\"|" tools/lirio-install/Cargo.toml
fi

# 4. Regenera Containerfile
./scripts/gen-containerfile.sh

echo ">>> Versão atualizada para ${VERSION} em:"
echo "    - rootfs/defaults/os-release"
echo "    - Containerfile.in + Containerfile"
echo "    - tools/lirio-install/Cargo.toml"
echo ">>> Próximos passos: just build-artifacts build-iso && just release ${VERSION}"
