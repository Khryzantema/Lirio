import? 'justfile.local'

default:
    @just --list

gen:
    ./scripts/gen-containerfile.sh

build: build-artifacts

build-artifacts: gen
    DOCKER_BUILDKIT=1 docker build -f Containerfile --target export --output type=local,dest=./out .

build-iso: gen
    DOCKER_BUILDKIT=1 docker build -f Containerfile --target export-iso --output type=local,dest=./out .

bump version:
    ./scripts/bump-version.sh {{version}}

release version="":
    ./scripts/mkrelease.sh {{version}}

apply: release
    sudo lirio-update apply --from ./out/release --force

clean:
    rm -rf out

clean-all: clean
    docker builder prune -af
