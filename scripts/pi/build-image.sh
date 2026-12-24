#!/bin/sh
# 公式の Raspberry Pi OS Lite に miharashi を載せた、SD カード用のイメージを作る。root 不要。
# 変えるのはブート領域だけで、導入は Pi の初回起動時に行う(先に scripts/pi/build-deb.sh が必要)
set -eu
umask 022
export PATH="$PATH:/usr/sbin:/sbin"
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PI=$ROOT/.wpe/pi
WORK=$ROOT/.wpe/image
BASE_DIR=raspios_lite_arm64-2026-12-22
BASE=2026-12-22-raspios-trixie-arm64-lite.img
BASE_URL=https://downloads.raspberrypi.com/raspios_lite_arm64/images/$BASE_DIR/$BASE.xz

die() { echo "$*" >&2; exit 1; }
usage() {
  cat <<U
使い方: scripts/pi/build-image.sh --config FILE --ssh-key FILE [オプション]
  --config FILE       miharashi の設定ファイル
  --ssh-key FILE      保守用のログインに使う公開鍵(.pub)
  --user NAME         保守用のユーザー名(既定 admin)
  --host-prefix NAME  ホスト名の先頭。後ろに基板の番号が付く(既定 miharashi)
  --timezone ZONE     既定 Asia/Tokyo
  --demo              デモ用の HMI も入れる(設定の url は http://127.0.0.1:8080/ にする)
  --writable          SD カードを読み取り専用にしない
  --output FILE       既定 .wpe/image/miharashi-<version>.img.xz
U
}
CONFIG= KEY= USER_NAME=admin PREFIX=miharashi ZONE=Asia/Tokyo DEMO= READONLY=1 OUT=
WARMUP_SEC=${WARMUP_SEC:-90}
while [ $# -gt 0 ]; do
  case $1 in
    --config) CONFIG=$2; shift ;;
    --ssh-key) KEY=$2; shift ;;
    --user) USER_NAME=$2; shift ;;
    --host-prefix) PREFIX=$2; shift ;;
    --timezone) ZONE=$2; shift ;;
    --output) OUT=$2; shift ;;
    --demo) DEMO=1 ;;
    --writable) READONLY=0 ;;
    -h|--help) usage; exit ;;
    *) usage >&2; exit 2 ;;
  esac
  shift
done
[ -f "$CONFIG" ] && [ -f "$KEY" ] || { usage >&2; exit 2; }
echo "$USER_NAME" | grep -qxE '[a-z][a-z0-9_-]{0,30}' || die "ユーザー名に使えない文字があります: $USER_NAME"
[ "$USER_NAME" != miharashi ] || die "ユーザー名 miharashi は表示用に使うため選べません"
echo "$PREFIX" | grep -qxE '[a-z][a-z0-9-]{0,40}' || die "ホスト名に使えない文字があります: $PREFIX"
echo "$ZONE" | grep -qxE '[A-Za-z0-9_+/-]+' || die "タイムゾーンが正しくありません: $ZONE"
ssh-keygen -l -f "$KEY" >/dev/null 2>&1 || die "公開鍵として読めません: $KEY"
! grep -q 'PRIVATE KEY' "$KEY" || die "秘密鍵が指定されています。公開鍵(.pub)を指定してください"
[ "$(grep -c . "$KEY")" = 1 ] || die "公開鍵は 1 つだけ書いてください: $KEY"
python3 -I - "$CONFIG" <<'P' || die "設定ファイルを直してください: $CONFIG"
import re, sys, tomllib
s = open(sys.argv[1], 'rb').read()
url = tomllib.loads(s.decode()).get('url')
if not isinstance(url, str) or not re.match(r'(https?|file)://', url):
    sys.exit('url がありません')
if len(re.findall(rb'^url[ \t]*=', s, re.M)) != 1:
    sys.exit('url は行頭に 1 回だけ書いてください')
P
VERSION=$(sed -n "s/^  version: '\(.*\)',/\1/p" "$ROOT/meson.build" | head -1)
DEB=$PI/deb/miharashi_${VERSION}_arm64.deb
[ -f "$DEB" ] || die "先に scripts/pi/build-deb.sh を実行してください"
for c in debugfs mcopy sfdisk xz; do command -v $c >/dev/null || die "$c が必要です(e2fsprogs, mtools, fdisk, xz-utils)"; done

mkdir -p "$WORK"
cd "$WORK"
if [ ! -f "$BASE" ]; then
  [ -f "$BASE.xz" ] || { curl -fsS -o "$BASE.xz.part" "$BASE_URL"; mv "$BASE.xz.part" "$BASE.xz"; }
  curl -fsS -o "$BASE.xz.sha256" "$BASE_URL.sha256"
  sha256sum -c "$BASE.xz.sha256"
  xz -dc -T0 "$BASE.xz" > "$BASE.part" && mv "$BASE.part" "$BASE"
fi
part() { sfdisk -J "$BASE" | python3 -Ic "import json,sys; print(json.load(sys.stdin)['partitiontable']['partitions'][$1]['start']*512)"; }
FAT_AT=$(part 0) EXT_AT=$(part 1)
from_root() { debugfs -R "cat $1" "$BASE?offset=$EXT_AT" 2>/dev/null; }

# 足りないパッケージを、元のイメージの導入状況から求めて署名検証つきで取得する
APT=$WORK/apt
rm -rf "$APT/etc" "$APT/empty"
mkdir -p "$APT/etc" "$APT/state/lists/partial" "$APT/cache/archives/partial" "$APT/empty/partial"
from_root /var/lib/dpkg/status > "$APT/state/status"
[ -s "$APT/state/status" ] || die "元のイメージを読めません"
for r in debian raspi; do
  from_root /etc/apt/sources.list.d/$r.sources | sed "s|/usr/share/keyrings/|$APT/etc/|" > "$APT/etc/$r.sources"
done
for k in debian-archive-keyring raspberrypi-archive-keyring; do
  # 名前がリンクのこともあるので、中身が取れたほうを使う
  from_root /usr/share/keyrings/$k.pgp > "$APT/etc/$k.pgp"
  [ -s "$APT/etc/$k.pgp" ] || die "$k を読めません"
done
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
APT::Sandbox::User "";
Debug::NoLocking "true";
S
export APT_CONFIG="$APT/apt.conf"
apt-get update -qq
apt-get install -y -qq --print-uris -o Dir::Cache::archives="$APT/empty" "$DEB" overlayroot |
  awk '/^\x27(http|https):/ { print $2 }' > "$APT/list"
[ -s "$APT/list" ] || die "必要なパッケージを求められませんでした"
apt-get install -y -qq --download-only "$DEB" overlayroot > /dev/null

P=$WORK/payload
rm -rf "$P"
mkdir -p "$P/debs"
while read -r f; do cp "$APT/cache/archives/$f" "$P/debs/"; done < "$APT/list"
cp "$DEB" "$P/debs/"
cp "$ROOT/packaging/image/firstboot.sh" "$ROOT/packaging/image/firstboot.service" "$ROOT/packaging/image/warmup.html" "$P/"
cp "$CONFIG" "$P/config.toml"
printf 'HOST_PREFIX=%s\nREADONLY=%s\nWARMUP_SEC=%s\n' "$PREFIX" "$READONLY" "$WARMUP_SEC" > "$P/image.conf"
if [ -n "$DEMO" ]; then
  mkdir "$P/demo"
  cp "$ROOT/demo/server.py" "$ROOT/demo/index.html" "$ROOT/packaging/miharashi-demo.service" "$P/demo/"
fi
cat > "$WORK/user-data" <<U
#cloud-config
hostname: $PREFIX
timezone: $ZONE
ssh_pwauth: false
users:
  - name: $USER_NAME
    shell: /bin/bash
    groups: [adm, sudo, video, audio, input, render, netdev]
    sudo: ["ALL=(ALL) NOPASSWD:ALL"]
    lock_passwd: true
    ssh_authorized_keys:
      - "$(cut -d' ' -f1,2 "$KEY")"
bootcmd:
  - [systemctl, mask, userconfig.service]
runcmd:
  - [install, -m, "644", /boot/firmware/miharashi/firstboot.service, /etc/systemd/system/miharashi-firstboot.service]
  - [systemctl, enable, miharashi-firstboot.service]
  - [systemctl, start, --no-block, miharashi-firstboot.service]
U

IMG=$WORK/miharashi.img
cp --sparse=always "$BASE" "$IMG"
FAT="$IMG@@$FAT_AT"
free=$(mdir -i "$FAT" :: | tr -d '  ' | sed -n 's/\([0-9]*\)bytesfree/\1/p')
need=$(du -sb "$P" | cut -f1)
[ "$free" -gt $((need + 60000000)) ] || die "ブート領域に入りません(必要 $need、空き $free)"
mcopy -i "$FAT" -s "$P" ::miharashi
mcopy -i "$FAT" -o "$WORK/user-data" ::user-data
: > "$WORK/ssh"
mcopy -i "$FAT" -o "$WORK/ssh" ::ssh
[ -n "$OUT" ] || OUT=$WORK/miharashi-$VERSION.img.xz
xz -T0 -1 -c "$IMG" > "$OUT.part"
mv "$OUT.part" "$OUT"
echo "$OUT ($(du -h "$OUT" | cut -f1)、追加パッケージ $(wc -l < "$APT/list") 個、$((need / 1000000)) MB)"
