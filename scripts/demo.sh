#!/bin/sh
# デモ用サーバーを起動し、miharashi で全画面表示する。miharashi を閉じるとサーバーも止まる
set -eu
cd "$(dirname "$0")/.."
PORT=${PORT:-8080}
python3 demo/server.py --port "$PORT" & SERVER=$!
trap 'kill $SERVER 2>/dev/null || true' EXIT
trap : INT TERM
sleep 1
kill -0 $SERVER || exit 1
./build/miharashi "http://127.0.0.1:$PORT/" || true
