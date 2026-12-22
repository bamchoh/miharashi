#!/bin/sh
# Raspberry Pi OS (trixie, arm64) 向けの sysroot を .wpe/pi/sysroot に作る。root 不要。
# Raspberry Pi OS の土台である Debian trixie のパッケージを署名検証して取得し、展開する。
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PI=$ROOT/.wpe/pi
APT=$PI/apt
SYSROOT=$PI/sysroot
PACKAGES="libc6-dev libstdc++-14-dev linux-libc-dev
  libglib2.0-dev libsoup-3.0-dev libepoxy-dev libinput-dev libharfbuzz-dev
  libicu-dev libjpeg-dev libpng-dev libwebp-dev libavif-dev libwoff-dev
  liblcms2-dev libxslt1-dev libxml2-dev libsqlite3-dev libgcrypt20-dev
  libtasn1-6-dev libseccomp-dev libfreetype-dev libfontconfig-dev
  libxkbcommon-dev libwayland-dev wayland-protocols libdrm-dev libgbm-dev
  libegl-dev libgles-dev libudev-dev libsystemd-dev zlib1g-dev
  libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev libgstreamer-plugins-bad1.0-dev"

mkdir -p "$APT/etc" "$APT/state/lists/partial" "$APT/cache/archives/partial"
: > "$APT/state/status"
: > "$APT/etc/keys.asc"
for key in archive-key-12 archive-key-13 archive-key-12-security archive-key-13-security release-13; do
  curl -fsS "https://ftp-master.debian.org/keys/$key.asc" >> "$APT/etc/keys.asc"
  echo >> "$APT/etc/keys.asc"
done
cat > "$APT/etc/debian.sources" <<S
Types: deb
URIs: https://deb.debian.org/debian
Suites: trixie trixie-updates
Components: main
Architectures: arm64
Signed-By: $APT/etc/keys.asc

Types: deb
URIs: https://deb.debian.org/debian-security
Suites: trixie-security
Components: main
Architectures: arm64
Signed-By: $APT/etc/keys.asc
S
cat > "$APT/apt.conf" <<S
Dir::State "$APT/state";
Dir::State::status "$APT/state/status";
Dir::Cache "$APT/cache";
Dir::Etc::sourcelist "/dev/null";
Dir::Etc::sourceparts "$APT/etc";
Dir::Etc::preferencesparts "/dev/null";
Dir::Etc::preferences "/dev/null";
APT::Architecture "arm64";
APT::Architectures { "arm64"; };
APT::Install-Recommends "false";
APT::Sandbox::User "";
Debug::NoLocking "true";
S
export APT_CONFIG="$APT/apt.conf"
apt-get update
# shellcheck disable=SC2086
apt-get install -y --download-only $PACKAGES

rm -rf "$SYSROOT.new"
mkdir -p "$SYSROOT.new/usr/lib"
ln -s usr/lib "$SYSROOT.new/lib"
# Ninja は「lib/../include」を「include」とみなすので、これがないと毎回すべて作り直す
ln -s usr/include "$SYSROOT.new/include"
for deb in "$APT"/cache/archives/*.deb; do
  dpkg-deb -x "$deb" "$SYSROOT.new"
done
# 絶対パスのリンクはホスト側を指してしまうため、sysroot 内を指す相対リンクに直す
find "$SYSROOT.new" -type l -lname '/*' | while read -r link; do
  ln -sfnr "$SYSROOT.new$(readlink "$link")" "$link"
done
# pkgconf は変数にも sysroot を付けるので、.pc 側の指定を外して二重になるのを防ぐ
grep -rl --include="*.pc" pc_sysrootdir "$SYSROOT.new/usr" | xargs -r sed -i "s/\${pc_sysrootdir}//g"
rm -rf "$SYSROOT"
mv "$SYSROOT.new" "$SYSROOT"
echo "sysroot: $SYSROOT ($(du -sh "$SYSROOT" | cut -f1))"
