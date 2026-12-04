#!/bin/sh
# Builds the arm64 release tarball in the Debian trixie arm64 container (Qt 6.8, runs on the Frame's Qt 6.10).
#   tools/make-release.sh [version]     -> out/frametanium-plus-<version>-linux-arm64.tar.gz
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
ver=${1:-$(git -C "$root" describe --tags --always --dirty | sed 's/^v//')}
. "$HOME/frame-build/containers/env.sh"
mkdir -p "$root/out/build-arm64"
podman run --rm --arch arm64 -v "$root":/src:Z localhost/ftplus-arm64 sh -c \
  'cmake -S /src -B /src/out/build-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF >/dev/null && cmake --build /src/out/build-arm64 --target frametanium-plus && strip /src/out/build-arm64/frametanium-plus'
pkg="frametanium-plus-$ver-linux-arm64"
stage="$root/out/$pkg"
rm -rf "$stage"; mkdir -p "$stage/bin" "$stage/art"
cp "$root/out/build-arm64/frametanium-plus" "$stage/bin/"
cp "$root/packaging/install.sh" "$root/packaging/uninstall.sh" "$root/packaging/run.sh" "$root/packaging/update-all.sh" "$stage/"
cp "$root"/art/*.png "$stage/art/"; rm -f "$stage/art/preview.png" "$stage/art/mark.png"
echo "$ver" > "$stage/VERSION"
cp "$root/LICENSE" "$stage/"
tar -C "$root/out" -czf "$root/out/$pkg.tar.gz" "$pkg"
echo "$root/out/$pkg.tar.gz"
