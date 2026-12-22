#!/bin/sh
# WPE WebKit のソースに patches/ の修正を当てる。当て済みなら何もしない
# 使い方: patch-wpe.sh ソースのディレクトリ(build-wpe.sh から呼ばれる)
set -eu
SRC=$1
ROOT=$(cd "$(dirname "$0")/.." && pwd)
for p in "$ROOT/patches/$(basename "$SRC")"/*.patch; do
  [ -f "$p" ] || continue
  if patch -d "$SRC" -p1 -R --dry-run -f -s < "$p" > /dev/null 2>&1; then continue; fi
  echo "パッチを当てます: $(basename "$p")"
  patch -d "$SRC" -p1 -N < "$p"
done
