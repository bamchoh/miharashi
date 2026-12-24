#!/bin/sh
# 読み取り専用の起動だけを行う、ごく小さい初期 RAM ディスク。
# 失敗したら終了する = カーネルパニック → cmdline の panic= の秒数後に再起動し、元の設定で起動する。
export PATH=/bin
die(){ echo "miharashi-init: $*"; exit 1; }
mount -t devtmpfs dev /dev && mount -t proc proc /proc && mount -t sysfs sys /sys || exit 1
exec >/dev/console 2>&1 </dev/console
read -r cmdline </proc/cmdline; uuid=; for a in $cmdline; do case $a in root=PARTUUID=*) uuid=${a#root=PARTUUID=};; esac; done
[ -n "$uuid" ] || die "root= がありません"
up(){ read -r t _ </proc/uptime; echo ${t%.*}; }
end=$(($(up)+10))
until dev=$(grep -lix "PARTUUID=$uuid" /sys/class/block/*/uevent); do
 [ "$(up)" -lt $end ] || die "SD カードが見つかりません"; usleep 20000
done
dev=${dev%/uevent}; dev=/dev/${dev##*/}
insmod /overlay.ko || die "overlay を読み込めません"
mount -t ext4 -o ro "$dev" /media/root-ro || die "$dev をマウントできません"
mount -t tmpfs -o mode=0755 tmpfs-root /media/root-rw || die tmpfs
mkdir -p /media/root-rw/overlay/etc /media/root-rw/overlay-workdir/_
mount -t overlay -o lowerdir=/media/root-ro,upperdir=/media/root-rw/overlay,workdir=/media/root-rw/overlay-workdir/_ overlayroot /root || die overlay
# / を書き込み可能で付け直そうとしないよう、fstab から / の行を外す
grep -vE '^[^#[:space:]]+[[:space:]]+/[[:space:]]' /media/root-ro/etc/fstab >/root/etc/fstab
mkdir -p /root/media/root-ro /root/media/root-rw
mount --move /media/root-ro /root/media/root-ro && mount --move /media/root-rw /root/media/root-rw || die move
[ -x /root/sbin/init ] || [ -L /root/sbin/init ] || die "/sbin/init がありません"
echo "miharashi-init: $dev を読み取り専用で起動します" >/dev/kmsg
umount /proc; umount /sys; mount --move /dev /root/dev
exec switch_root /root /sbin/init
