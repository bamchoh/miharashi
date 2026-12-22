#!/bin/sh
# miharashi-readonly が cmdline.txt を正しく書き換えるかを、仮のブート領域で確かめる
set -eu
CMD=$1
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir "$T/bin" "$T/boot"
printf '#!/bin/sh\necho "$*" >> "%s/reboot"\n' "$T" > "$T/bin/systemctl"
printf '#!/bin/sh\ncat "%s/hooks"\n' "$T" > "$T/bin/lsinitramfs"
printf '#!/bin/sh\necho "$*" >> "%s/mounts"\n' "$T" > "$T/bin/mount"
printf '#!/bin/sh\ncat "%s/options"\n' "$T" > "$T/bin/findmnt"
chmod +x "$T/bin/"*
export PATH="$T/bin:$PATH" MIHARASHI_BOOT="$T/boot" MIHARASHI_PROC_CMDLINE="$T/proc"
BASE='console=tty1 root=PARTUUID=12-02 rootwait'
echo "$BASE" > "$T/boot/cmdline.txt"; echo "$BASE" > "$T/proc"; echo 'arm_64bit=1' > "$T/boot/config.txt"
echo rw,relatime > "$T/options"; : > "$T/hooks"
is() { [ "$2" = "$3" ] || { echo "NG $1: [$2] (期待: [$3])"; exit 1; }; echo "ok $1"; }
run() { sh "$CMD" "$@" >"$T/out" 2>&1; }

run enable && { echo "NG overlayroot なしで成功した"; exit 1; }
is 'overlayroot がなければ変更しない' "$(cat "$T/boot/cmdline.txt")" "$BASE"
run try && { echo "NG overlayroot なしで成功した"; exit 1; }
[ ! -e "$T/reboot" ] || { echo "NG 再起動した"; exit 1; }
echo scripts/init-bottom/overlayroot > "$T/hooks"

run try
is 'try は cmdline.txt を変えない' "$(cat "$T/boot/cmdline.txt")" "$BASE"
is 'try 用の起動パラメーター' "$(cat "$T/boot/miharashi-try-cmdline.txt")" "overlayroot=tmpfs $BASE"
is 'tryboot.txt' "$(tail -2 "$T/boot/tryboot.txt" | paste -sd' ')" '[all] cmdline=miharashi-try-cmdline.txt'
is 'config.txt の内容を引き継ぐ' "$(head -1 "$T/boot/tryboot.txt")" 'arm_64bit=1'
is '1 回だけの再起動' "$(cat "$T/reboot")" 'reboot --reboot-argument=0 tryboot'

run enable; run enable
is 'enable は 2 回でも 1 語' "$(cat "$T/boot/cmdline.txt")" "overlayroot=tmpfs $BASE"
is '1 行のまま' "$(wc -l < "$T/boot/cmdline.txt" | tr -d ' ')" 1
[ ! -e "$T/boot/tryboot.txt" ] || { echo "NG tryboot.txt が残った"; exit 1; }
run status; is 'status' "$(paste -sd/ "$T/out")" '現在: 書き込み可/次の起動: 読み取り専用'

echo ro,relatime > "$T/options"; : > "$T/mounts"
run disable
is 'disable で元に戻る' "$(cat "$T/boot/cmdline.txt")" "$BASE"
is '書くときだけ書き込み可にする' "$(paste -sd/ "$T/mounts")" "-o remount,rw $T/boot/-o remount,ro $T/boot"
echo "a overlayroot=tmpfs overlayroot=tmpfs b" > "$T/boot/cmdline.txt"
run disable; is '重複も消す' "$(cat "$T/boot/cmdline.txt")" 'a b'
printf 'a overlayroot=tmpfs' > "$T/boot/cmdline.txt"
run disable; is '末尾でも消す' "$(cat "$T/boot/cmdline.txt")" 'a'
echo other > "$T/boot/tryboot.txt"
run try && { echo "NG 他の tryboot.txt を上書きした"; exit 1; }
is '他の tryboot.txt は残す' "$(cat "$T/boot/tryboot.txt")" other
