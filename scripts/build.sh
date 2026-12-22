#!/bin/sh
# miharashi 本体をビルドする(先に build-wpe.sh が必要)
set -eu
cd "$(dirname "$0")/.."
MESON_VERSION=1.9.1
MESON=.wpe/meson-$MESON_VERSION/meson.py
[ -f "$MESON" ] || curl -fsSL "https://github.com/mesonbuild/meson/releases/download/$MESON_VERSION/meson-$MESON_VERSION.tar.gz" | tar xz -C .wpe
export PKG_CONFIG_PATH="$PWD/.wpe/prefix/lib/pkgconfig"
[ -d build ] || python3 "$MESON" setup build -Dlauncher=enabled -Dc_link_args="-Wl,-rpath,$PWD/.wpe/prefix/lib"
python3 "$MESON" compile -C build
python3 "$MESON" test -C build
