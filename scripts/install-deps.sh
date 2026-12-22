#!/bin/sh
# WPE WebKit 2.54 のビルドと実行に必要なパッケージ (Ubuntu 26.04)。sudo で実行する
set -eu
apt-get install -y --no-install-recommends \
  build-essential ninja-build pkg-config python3 perl gperf ruby unifdef \
  libglib2.0-dev libsoup-3.0-dev libepoxy-dev libinput-dev libharfbuzz-dev \
  libicu-dev libjpeg-dev libpng-dev libwebp-dev libavif-dev libwoff-dev \
  liblcms2-dev libxslt1-dev libxml2-dev libsqlite3-dev libgcrypt20-dev \
  libtasn1-6-dev libseccomp-dev libfreetype-dev libfontconfig-dev \
  libxkbcommon-dev libwayland-dev wayland-protocols libdrm-dev libgbm-dev \
  libegl-dev libgles-dev libudev-dev libsystemd-dev zlib1g-dev \
  bubblewrap xdg-dbus-proxy \
  libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev libgstreamer-plugins-bad1.0-dev \
  gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-libav gstreamer1.0-alsa
