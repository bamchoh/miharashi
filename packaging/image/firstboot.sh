#!/bin/sh
# マスターイメージの初回設定。Pi の上で 1 回だけ動き、終わると再起動する。
# 途中で電源が切れても、次の起動で最初からやり直せる。ネットワークは使わない
set -eu
BOOT=/boot/firmware
SRC=$BOOT/miharashi
LOG=$SRC/firstboot.log
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8
exec >> "$LOG" 2>&1

say() { echo "$(cut -d' ' -f1 /proc/uptime) $*"; sync "$LOG"; }
# 画面の文字表示は日本語を出せないので英語にする
screen() { printf '\n  miharashi: %s\n' "$*" > /dev/tty1 2>/dev/null || true; }
finish() {
  rc=$?
  [ $rc = 0 ] && return
  say "失敗しました(終了コード $rc)。電源を入れ直すとやり直します"
  systemctl stop miharashi 2>/dev/null || true
  screen "SETUP FAILED. See miharashi/firstboot.log on the boot partition."
}
trap finish EXIT

. "$SRC/image.conf"
say "初回設定を始めます"
screen "first boot setup (about 5 minutes). Do not turn off the power."

# 1 台ごとに違う名前にする(基板のシリアル番号の末尾 6 桁)
serial=$(tr -d '\0' < /proc/device-tree/serial-number 2>/dev/null | tail -c 6)
name=$HOST_PREFIX${serial:+-$serial}
hostnamectl set-hostname "$name"
sed -i '/^127\.0\.1\.1/d' /etc/hosts
printf '127.0.1.1\t%s\n' "$name" >> /etc/hosts
say "ホスト名: $name"

dpkg --configure -a
# 取得元をすべて無効にして、イメージに入れたパッケージだけを使う
apt-get install -y -o Dir::Etc::sourcelist=/dev/null -o Dir::Etc::sourceparts=/dev/null \
  -o Dpkg::Options::=--force-confold "$SRC"/debs/*.deb
say "ソフトを導入しました"

if [ -d "$SRC/demo" ]; then
  install -D -m 755 "$SRC/demo/server.py" /opt/miharashi/demo/server.py
  install -D -m 644 "$SRC/demo/index.html" /opt/miharashi/demo/index.html
  install -m 644 "$SRC/demo/miharashi-demo.service" /etc/systemd/system/
  systemctl enable --now miharashi-demo
fi

# 描画と音声の初回準備を済ませ、結果を SD カードに残す
systemctl stop miharashi 2>/dev/null || true
install -m 644 "$SRC/warmup.html" /var/lib/miharashi/warmup.html
sed -E 's|^url[[:space:]]*=.*|url = "file:///var/lib/miharashi/warmup.html"|' "$SRC/config.toml" > /etc/miharashi/config.toml
since=$(date +%s)
systemctl start miharashi || true
shown=
for _ in $(seq "$WARMUP_SEC"); do
  sleep 1
  journalctl _COMM=miharashi --since "@$since" -o cat --no-pager | grep -q 最初の画面を表示しました && { shown=1; break; }
done
if [ -n "$shown" ]; then sleep 20; say "画面に表示できました"; else say "警告: 画面に表示できませんでした。モニターの接続を確認してください"; fi
systemctl stop miharashi || true
rm -f /var/lib/miharashi/warmup.html

install -m 644 "$SRC/config.toml" /etc/miharashi/config.toml
if grep -qE '^\[admin\]' "$SRC/config.toml" && [ ! -s /etc/miharashi/admin.token ]; then
  (umask 077; od -An -N32 -tx1 /dev/urandom | tr -d ' \n' > /etc/miharashi/admin.token.new)
  chown root:miharashi /etc/miharashi/admin.token.new
  chmod 640 /etc/miharashi/admin.token.new
  mv /etc/miharashi/admin.token.new /etc/miharashi/admin.token
  say "管理 API のトークンを作りました"
fi

sed -i 's/^camera_auto_detect=1/camera_auto_detect=0/' "$BOOT/config.txt"
touch /etc/cloud/cloud-init.disabled
systemctl enable miharashi
if [ "$READONLY" = 1 ]; then miharashi-readonly enable; fi
systemctl disable miharashi-firstboot
# ここから先は失敗しても、次の起動では普通に動く
apt-get clean
rm -rf "$SRC/debs" "$SRC/demo"
say "初回設定が終わりました。再起動します"
screen "setup finished. Rebooting."
sync
systemctl reboot
