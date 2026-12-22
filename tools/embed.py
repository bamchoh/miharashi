#!/usr/bin/env python3
"""テキストファイルを C の配列に変換する: embed.py 入力 出力 変数名"""
import sys

src, dst, name = sys.argv[1:]
data = open(src, "rb").read() + b"\0"
with open(dst, "w") as f:
    f.write(f"static const unsigned char {name}[] = {{\n")
    for i in range(0, len(data), 16):
        f.write("  " + ", ".join(map(str, data[i:i + 16])) + ",\n")
    f.write("};\n")
