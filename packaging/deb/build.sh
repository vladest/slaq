#!/bin/sh
# Build with the target release's compiler and dependency database.
set -eu
repo=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
qt=$(realpath "${1:?Pass the path to a Jammy-compatible Qt 6.12 desktop SDK}")
out=$(realpath -m "${2:-$repo/build/deb-jammy}")
mkdir -p "$out"
docker build -t slaq-deb:jammy "$repo/packaging/deb"
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp \
    -v "$repo:/src:ro" -v "$qt:/opt/qt:ro" -v "$out:/build" \
    -w /build slaq-deb:jammy sh -ec '
        cmake -S /src -B . -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_PREFIX_PATH=/opt/qt -DSLAQ_PACKAGE_DEB=ON
        cmake --build . --parallel "${1:-4}"
        cpack -G DEB
    ' sh "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
