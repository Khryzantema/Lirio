default:
    @just --list

gen:
    ./scripts/gen-containerfile.sh

build: build-artifacts

build-artifacts: gen
    DOCKER_BUILDKIT=1 docker build -f Containerfile --target export --output type=local,dest=./out .

build-iso: gen
    DOCKER_BUILDKIT=1 docker build -f Containerfile --target export-iso --output type=local,dest=./out .

# Empacota out/release e aplica no próximo slot A/B/C desta máquina Lírio
apply: release
    sudo ./rootfs/bin/lirio-update apply --from "{{invocation_directory()}}/out/release" --force

# Compila (em ~5s via lirio-cutefish-sdk) e abre o preview local da lirio-appstore
appstore:
    docker run --rm -v "{{invocation_directory()}}/tools/lirio-appstore:/src" -v /tmp/appstore-build:/tmp/work lirio-cutefish-sdk sh -c 'cmake -S /src -B /tmp/work -G Ninja -DCMAKE_PREFIX_PATH=/build/out/stage/usr -DCMAKE_CXX_FLAGS="-isystem /build/out/stage/usr/include/freetype2 -isystem /build/out/stage/usr/include/harfbuzz -idirafter /build/out/stage/usr/include" -DCMAKE_EXE_LINKER_FLAGS="-L/build/out/stage/usr/lib -Wl,-rpath-link,/build/out/stage/usr/lib" -DCMAKE_BUILD_TYPE=Release && cmake --build /tmp/work -j$(nproc)'
    /tmp/appstore-build/lirio-appstore

# Abre o instalador drag-and-drop com um arquivo local (.AppImage, .flatpak, .flatpakref)
appstore-installer file:
    /tmp/appstore-build/lirio-appstore "{{file}}"

# Publica os artefatos locais (out/release/* + out/lirio-live.iso) direto no GitHub Releases via gh
publish version:
    ./scripts/mkrelease.sh {{version}}
    gh release create "v{{version}}" \
        out/release/manifest.env \
        out/release/system.erofs \
        out/release/bzImage \
        out/release/initramfs.cpio.gz \
        $( [ -f out/lirio-live.iso ] && echo out/lirio-live.iso ) \
        --title "Lírio Linux v{{version}}" \
        --generate-notes

# Compila artefatos + Live ISO com EROFS zstd nível 15 e publica tudo no GitHub Releases
publish-iso version: gen
    DOCKER_BUILDKIT=1 docker build -f Containerfile --build-arg EROFS_ZSTD_LEVEL=15 --target export --output type=local,dest=./out .
    DOCKER_BUILDKIT=1 docker build -f Containerfile --build-arg EROFS_ZSTD_LEVEL=15 --target export-iso --output type=local,dest=./out .
    ./scripts/mkrelease.sh {{version}}
    (cd out/release && sha256sum system.erofs bzImage initramfs.cpio.gz manifest.env > SHA256SUMS)
    (cd out && sha256sum lirio-live.iso >> release/SHA256SUMS)
    gh release create "v{{version}}" \
        out/release/manifest.env \
        out/release/system.erofs \
        out/release/bzImage \
        out/release/initramfs.cpio.gz \
        out/lirio-live.iso \
        out/release/SHA256SUMS \
        --title "Lírio Linux v{{version}}" \
        --generate-notes

build-image:
    sudo ./scripts/mkimage.sh

dev: build-artifacts build-image run

run:
    ./scripts/run-qemu.sh

run-gui:
    ISO="" DISK_IMG=out/disk.img EVDEV=1 ./scripts/run-vm-nvidia.sh

run-gui-evdev:
    ISO="" DISK_IMG=out/disk.img EVDEV=1 ./scripts/run-vm-nvidia.sh

run-live:
    [ -f out/install-test.img ] || truncate -s 20G out/install-test.img
    EVDEV=1 DISK_IMG=out/install-test.img ./scripts/run-vm-nvidia.sh

# Roda out/lirio-live.iso (Docker + QEMU) com KVM, GPU (NVIDIA ou Mesa), evdev, disco e 16 GB de RAM
run-vm:
    [ -f out/install-test.img ] || truncate -s 20G out/install-test.img
    DISK_IMG=out/install-test.img ./scripts/run-vm-nvidia.sh

run-live-evdev:
    [ -f out/install-test.img ] || truncate -s 20G out/install-test.img
    EVDEV=1 DISK_IMG=out/install-test.img ./scripts/run-vm-nvidia.sh

run-live-install:
    [ -f out/install-test.img ] || truncate -s 20G out/install-test.img
    EVDEV=1 DISK_IMG=out/install-test.img ./scripts/run-vm-nvidia.sh

run-live-install-evdev:
    [ -f out/install-test.img ] || truncate -s 20G out/install-test.img
    EVDEV=1 DISK_IMG=out/install-test.img ./scripts/run-vm-nvidia.sh

run-installed:
    ISO="" EVDEV=1 DISK_IMG=out/install-test.img ./scripts/run-vm-nvidia.sh

run-installed-evdev:
    ISO="" EVDEV=1 DISK_IMG=out/install-test.img ./scripts/run-vm-nvidia.sh

bump version:
    ./scripts/bump-version.sh {{version}}

release version="":
    ./scripts/mkrelease.sh {{version}}

push-cache: gen
    docker buildx inspect lirio-cache >/dev/null 2>&1 || docker buildx create --name lirio-cache --driver docker-container
    rm -rf /tmp/lirio-build && mkdir -p /tmp/lirio-build
    (umask 022 && git archive HEAD | tar -x -C /tmp/lirio-build && cp Containerfile /tmp/lirio-build/Containerfile && chmod -R go-w /tmp/lirio-build)
    cd /tmp/lirio-build && docker buildx build --builder lirio-cache -f Containerfile --target export \
        --cache-from type=registry,ref=ghcr.io/khryzantema/lirio-buildcache:main \
        --cache-to type=registry,ref=ghcr.io/khryzantema/lirio-buildcache:main,mode=max \
        --output type=local,dest="{{invocation_directory()}}/out" .
    cd /tmp/lirio-build && docker buildx build --builder lirio-cache -f Containerfile --target export-iso \
        --cache-from type=registry,ref=ghcr.io/khryzantema/lirio-buildcache:main \
        --cache-from type=registry,ref=ghcr.io/khryzantema/lirio-buildcache:iso \
        --cache-to type=registry,ref=ghcr.io/khryzantema/lirio-buildcache:iso,mode=max \
        --output type=local,dest="{{invocation_directory()}}/out" .

build-artifacts-cached: gen
    DOCKER_BUILDKIT=1 docker build -f Containerfile --target export --cache-from ghcr.io/khryzantema/lirio-buildcache:main --output type=local,dest=./out .

serve-update:
    python3 -m http.server 8080 -d out/release

clean:
    rm -rf out

# limpa também os caches (fontes baixadas, ccache, cargo) e layers
clean-all: clean
    docker builder prune -af
