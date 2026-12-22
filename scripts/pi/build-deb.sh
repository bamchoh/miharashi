#!/bin/sh
# miharashi 本体を Pi 4 向けにビルドし、WPE WebKit ごと 1 つの deb にまとめる
# (先に scripts/pi/build-wpe.sh が必要)
set -eu
umask 022
unset PKG_CONFIG_PATH PKG_CONFIG_LIBDIR # PC 用の設定が混ざらないようにする
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PI=$ROOT/.wpe/pi
SYSROOT=$PI/sysroot
STAGE=$PI/stage
OUT=$PI/deb
MESON_VERSION=1.9.1
MESON=$ROOT/.wpe/meson-$MESON_VERSION/meson.py
[ -f "$STAGE/opt/miharashi/lib/pkgconfig/wpe-webkit-2.0.pc" ] || {
  echo "先に scripts/pi/build-wpe.sh を実行してください" >&2; exit 1; }
[ -f "$MESON" ] || curl -fsSL "https://github.com/mesonbuild/meson/releases/download/$MESON_VERSION/meson-$MESON_VERSION.tar.gz" | tar xz -C "$ROOT/.wpe"

# WPE の .pc は /opt/miharashi を指すので、sysroot からも同じパスで見えるようにする
mkdir -p "$SYSROOT/opt" "$OUT"
ln -sfnr "$STAGE/opt/miharashi" "$SYSROOT/opt/miharashi"
cat > "$PI/cross.ini" <<C
[binaries]
c = ['clang', '--target=aarch64-linux-gnu', '--sysroot=$SYSROOT']
c_ld = 'lld'
pkg-config = 'pkg-config'
[properties]
sys_root = '$SYSROOT'
pkg_config_libdir = ['$SYSROOT/opt/miharashi/lib/pkgconfig', '$SYSROOT/usr/lib/aarch64-linux-gnu/pkgconfig', '$SYSROOT/usr/share/pkgconfig']
[built-in options]
c_args = ['-mcpu=cortex-a72']
c_link_args = ['-Wl,-rpath,/opt/miharashi/lib']
[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'cortex-a72'
endian = 'little'
C
rm -rf "$PI/build-app"
python3 "$MESON" setup "$PI/build-app" "$ROOT" --cross-file "$PI/cross.ini" \
  --prefix=/opt/miharashi --buildtype=release -Dlauncher=enabled -Dtests=false
python3 "$MESON" compile -C "$PI/build-app"

VERSION=$(sed -n "s/^  version: '\(.*\)',/\1/p" "$ROOT/meson.build" | head -1)
PKG=$OUT/root
rm -rf "$PKG"
mkdir -p "$PKG/DEBIAN" "$PKG/opt/miharashi/bin" "$PKG/etc/miharashi" "$PKG/usr/lib/systemd/system"
cp -a "$STAGE/opt/miharashi/lib" "$STAGE/opt/miharashi/libexec" "$PKG/opt/miharashi/"
[ ! -d "$STAGE/opt/miharashi/share" ] || cp -a "$STAGE/opt/miharashi/share" "$PKG/opt/miharashi/"
rm -rf "$PKG/opt/miharashi/lib/pkgconfig"
install -m 755 "$PI/build-app/miharashi" "$PKG/opt/miharashi/bin/miharashi"
install -m 644 "$ROOT/packaging/miharashi.service" "$PKG/usr/lib/systemd/system/"
install -m 644 "$ROOT/packaging/config.toml" "$PKG/etc/miharashi/"
# SD カードの読み取り専用化
RO=$ROOT/packaging/readonly
UNITS=$PKG/usr/lib/systemd/system
install -D -m 755 "$RO/miharashi-readonly" "$PKG/usr/sbin/miharashi-readonly"
install -D -m 644 "$RO/swap.conf" "$PKG/usr/lib/rpi/swap.conf.d/50-miharashi.conf"
install -m 644 "$RO/miharashi-boot-readonly.service" "$UNITS/"
install -D -m 644 "$RO/remount-fs.conf" "$UNITS/systemd-remount-fs.service.d/miharashi-readonly.conf"
mkdir -p "$UNITS/multi-user.target.wants"
ln -s ../miharashi-boot-readonly.service "$UNITS/multi-user.target.wants/"
for t in apt-daily apt-daily-upgrade man-db dpkg-db-backup e2scrub_all fstrim; do
  install -D -m 644 "$RO/timer.conf" "$UNITS/$t.timer.d/miharashi-readonly.conf"
done
for f in postinst prerm postrm; do install -m 755 "$ROOT/packaging/debian/$f" "$PKG/DEBIAN/$f"; done
install -m 644 "$ROOT/packaging/debian/conffiles" "$PKG/DEBIAN/conffiles"

# 実際にリンクしているライブラリから、依存パッケージを求める
find "$PKG/opt" -type f | while read -r f; do
  LC_ALL=C readelf -d "$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'
done | sort -u > "$OUT/needed"
# どのパッケージがどのライブラリを含むかの一覧(sysroot のパッケージが変わったときだけ作り直す)
INDEX=$OUT/libs.index
if [ ! -s "$INDEX" ] || [ "$SYSROOT" -nt "$INDEX" ]; then
  export OUT
  find "$PI/apt/cache/archives" -name '*.deb' -print0 | xargs -0 -P 4 -I{} sh -c '
    pkg=$(dpkg-deb -f "$1" Package)
    dpkg-deb --fsys-tarfile "$1" | tar t | sed -n "s|.*/\\([^/]*\\.so\\.[^/]*\\)\$|\\1 $pkg|p"' _ {} > "$INDEX.new"
  mv "$INDEX.new" "$INDEX"
fi
: > "$OUT/depends"
while read -r so; do
  [ ! -e "$PKG/opt/miharashi/lib/$so" ] || continue
  dep=$(awk -v so="$so" '$1 == so { print $2; exit }' "$INDEX")
  [ -n "$dep" ] || { echo "$so を含むパッケージが見つかりません" >&2; exit 1; }
  echo "$dep" >> "$OUT/depends"
done < "$OUT/needed"
DEPENDS=$(sort -u "$OUT/depends" | paste -sd, | sed 's/,/, /g')
cat > "$PKG/DEBIAN/control" <<C
Package: miharashi
Version: $VERSION
Architecture: arm64
Maintainer: miharashi project <noreply@example.invalid>
Installed-Size: $(du -sk --exclude=DEBIAN "$PKG" | cut -f1)
Depends: $DEPENDS, libegl1, libgles2, libgl1-mesa-dri, bubblewrap, xdg-dbus-proxy, fonts-noto-cjk, libpam-systemd, gstreamer1.0-plugins-base, gstreamer1.0-plugins-good, gstreamer1.0-plugins-bad, gstreamer1.0-libav, gstreamer1.0-alsa, gstreamer1.0-gl
Suggests: overlayroot
Section: web
Priority: optional
Description: WPE WebKit kiosk browser for a single HMI page
 Includes its own copy of WPE WebKit under /opt/miharashi.
C
# ビルド時の umask によらず、root 以外が書き込めない権限にそろえる
chmod -R go-w "$PKG"
dpkg-deb --root-owner-group -Zxz --build "$PKG" "$OUT/miharashi_${VERSION}_arm64.deb"
