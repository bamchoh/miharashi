#!/bin/sh
# WPE WebKit を .wpe/prefix にビルドする。並列数は JOBS で変更できる
set -eu
VERSION=2.54.5
SHA256=f9b8bad19d2873a5a433b2d69877319ad1d910cb10fce7d35e2ae8ac42f6f77c
JOBS=${JOBS:-3}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
TARBALL=$ROOT/.wpe/src/wpewebkit-$VERSION.tar.xz
SRC=$ROOT/.wpe/src/wpewebkit-$VERSION
mkdir -p "$ROOT/.wpe/src"
[ -f "$TARBALL" ] || curl -fL -o "$TARBALL" "https://wpewebkit.org/releases/wpewebkit-$VERSION.tar.xz"
echo "$SHA256  $TARBALL" | sha256sum -c -
[ -d "$SRC" ] || tar xf "$TARBALL" -C "$ROOT/.wpe/src"
"$ROOT/scripts/patch-wpe.sh" "$SRC"
cmake -S "$SRC" -B "$ROOT/.wpe/build" -G Ninja \
  -DPORT=WPE -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$ROOT/.wpe/prefix" -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_INSTALL_RPATH="$ROOT/.wpe/prefix/lib" \
  -DENABLE_WPE_PLATFORM=ON -DENABLE_WPE_PLATFORM_DRM=ON \
  -DENABLE_WPE_PLATFORM_WAYLAND=ON -DENABLE_WPE_PLATFORM_HEADLESS=ON \
  -DENABLE_WPE_LEGACY_API=OFF \
  -DENABLE_DOCUMENTATION=OFF -DENABLE_INTROSPECTION=OFF -DENABLE_WEBDRIVER=OFF \
  -DENABLE_SPELLCHECK=OFF -DENABLE_SPEECH_SYNTHESIS=OFF -DENABLE_GAMEPAD=OFF \
  -DUSE_ATK=OFF -DUSE_FLITE=OFF -DUSE_JPEGXL=OFF -DUSE_LIBHYPHEN=OFF \
  -DUSE_LIBBACKTRACE=OFF -DUSE_SYSPROF_CAPTURE=OFF
cmake --build "$ROOT/.wpe/build" -j "$JOBS"
cmake --install "$ROOT/.wpe/build"
