#!/bin/sh
# the linux uber-beta tarball into release/Fluxion-<version>/, from build-pc/fluxion-desktop and the system's libSDL3
# usage: sh tools/linux-tarball.sh v0.2.0   (make pc first)
set -e
cd "$(dirname "$0")/.."
v=${1:?usage: sh tools/linux-tarball.sh vX.Y.Z}
n=${v#v}
bin=build-pc/fluxion-desktop
[ -x "$bin" ] || { echo "no $bin, make pc first"; exit 1; }
sdl=$(ldd "$bin" | sed -n 's/.*libSDL3.so.0 => \([^ ]*\).*/\1/p')
[ -f "$sdl" ] || { echo "can't find libSDL3 for $bin"; exit 1; }
out=release/Fluxion-$v
name="Fluxion-Linux-x86_64-$n(uber-beta)"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d="$tmp/Fluxion-$n-uber-beta"
mkdir -p "$d/lib" "$out"
cp "$bin" "$d/fluxion-desktop"
cp "$(readlink -f "$sdl")" "$d/lib/libSDL3.so.0"
cp tools/linux/fluxion.sh "$d/fluxion.sh"
chmod +x "$d/fluxion.sh" "$d/fluxion-desktop"
: > "$d/portable"
cp tools/linux/README-linux.txt tools/linux/LICENSE-SDL3.txt "$d/"
cp LICENSE "$d/LICENSE"
cp src/engine/LICENSE "$d/LICENSE-PineappleCAS"
cp src/render/vfonts-LICENSE.txt "$d/LICENSE-DejaVu.txt"
tar -czf "$out/$name.tar.gz" -C "$tmp" "Fluxion-$n-uber-beta"
ls -l "$out/$name.tar.gz"
