#!/usr/bin/env bash
# Gera o Containerfile a partir do Containerfile.in: um passo (layer) por pacote.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."

emit() {
    local d base local_src
    for d in packages/"$1"/*/; do
        d="${d%/}"
        [ -f "$d/pkg.sh" ] || continue
        base="$(basename "$d")"
        local_src="$(sed -n 's/^PKG_LOCAL_SRC="\([^"]*\)"/\1/p' "$d/pkg.sh" | head -n 1)"
        if [ -n "$local_src" ]; then
            printf 'COPY %s/ ./%s/\n' "$local_src" "$local_src"
        fi
        printf 'COPY %s/ ./%s/\n' "$d" "$d"
        printf 'RUN --mount=type=cache,id=lirio-src,target=/build/out/src \\\n'
        printf '    --mount=type=cache,id=lirio-ccache,target=/root/.cache/ccache \\\n'
        printf '    --mount=type=cache,id=lirio-cargo,target=/root/.cargo \\\n'
        printf '    --mount=type=tmpfs,target=/tmp \\\n'
        printf '    ./scripts/lirio-pkg.sh %s/pkg.sh\n' "$d"
    done
}

while IFS= read -r line; do
    case "$line" in
        '#@CORE@')               emit 01-core ;;
        '#@SYSTEM@')             emit 02-system ;;
        '#@USERLAND@')           emit 03-userland ;;
        '#@GRAPHICS@')           emit 04-graphics ;;
        '#@CUTEFISH_DEPS@')      emit 05-cutefish-deps ;;
        '#@CUTEFISH@')           emit 06-cutefish ;;
        '#@FLATPAK@')            emit 07-flatpak ;;
        '#@CUTEFISH_APPS@')      emit 08-cutefish-apps ;;
        '#@DESKTOP_SERVICES@')   emit 09-desktop-services ;;
        '#@VULKAN_MESA@')        emit 10-vulkan-mesa ;;
        '#@DESKTOP_EXPERIENCE@') emit 11-desktop-experience ;;
        *)                       printf '%s\n' "$line" ;;
    esac
done < Containerfile.in > Containerfile
echo ">>> Containerfile gerado."
