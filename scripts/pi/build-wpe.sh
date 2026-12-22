#!/bin/sh
# Raspberry Pi 4 向けに WPE WebKit をクロスビルドする(先に make-sysroot.sh が必要)
# 使い方: build-wpe.sh [configure|build]  引数なしなら両方。並列数は JOBS(既定 3)
# Pi での導入先は /opt/miharashi。この PC では .wpe/pi/stage の下に出力する
set -eu
VERSION=2.54.5
SHA256=f9b8bad19d2873a5a433b2d69877319ad1d910cb10fce7d35e2ae8ac42f6f77c
JOBS=${JOBS:-3}
STEP=${1:-all}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PI=$ROOT/.wpe/pi
TARBALL=$ROOT/.wpe/src/wpewebkit-$VERSION.tar.xz
SRC=$ROOT/.wpe/src/wpewebkit-$VERSION
export PI_SYSROOT="$PI/sysroot"
export PKG_CONFIG_LIBDIR="$PI_SYSROOT/usr/lib/aarch64-linux-gnu/pkgconfig:$PI_SYSROOT/usr/share/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="$PI_SYSROOT"
[ -d "$PI_SYSROOT" ] || { echo "先に scripts/pi/make-sysroot.sh を実行してください" >&2; exit 1; }
mkdir -p "$ROOT/.wpe/src"
[ -f "$TARBALL" ] || curl -fL -o "$TARBALL" "https://wpewebkit.org/releases/wpewebkit-$VERSION.tar.xz"
echo "$SHA256  $TARBALL" | sha256sum -c -
[ -d "$SRC" ] || tar xf "$TARBALL" -C "$ROOT/.wpe/src"
"$ROOT/scripts/patch-wpe.sh" "$SRC"
if [ "$STEP" != build ]; then
  cmake -S "$SRC" -B "$PI/build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/scripts/pi/toolchain.cmake" \
    -DPORT=WPE -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/opt/miharashi -DCMAKE_INSTALL_LIBDIR=lib \
    -DCMAKE_INSTALL_RPATH=/opt/miharashi/lib \
    -DENABLE_WPE_PLATFORM=ON -DENABLE_WPE_PLATFORM_DRM=ON \
    -DENABLE_WPE_PLATFORM_WAYLAND=ON -DENABLE_WPE_PLATFORM_HEADLESS=ON \
    -DENABLE_WPE_LEGACY_API=OFF \
    -DBWRAP_EXECUTABLE=/usr/bin/bwrap -DDBUS_PROXY_EXECUTABLE=/usr/bin/xdg-dbus-proxy \
    -DENABLE_DOCUMENTATION=OFF -DENABLE_INTROSPECTION=OFF -DENABLE_WEBDRIVER=OFF \
    -DENABLE_SPELLCHECK=OFF -DENABLE_SPEECH_SYNTHESIS=OFF -DENABLE_GAMEPAD=OFF \
    -DUSE_ATK=OFF -DUSE_FLITE=OFF -DUSE_JPEGXL=OFF -DUSE_LIBHYPHEN=OFF \
    -DUSE_LIBBACKTRACE=OFF -DUSE_SYSPROF_CAPTURE=OFF
fi
if [ "$STEP" != configure ]; then
  cmake --build "$PI/build" -j "$JOBS"
  DESTDIR="$PI/stage" cmake --install "$PI/build" --strip
fi
