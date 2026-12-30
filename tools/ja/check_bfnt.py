#!/usr/bin/env python3
"""カメラから届いた BFNT.TXT（フォントテストの一覧）を、対訳表の文字と突き合わせる。

使い方: tools/ja/check_bfnt.py BFNT.TXT [対訳表.tsv]
次の一手の選び方は docs/ja/日本語表示の設計.md の「BFNT.TXT が届いたら」。
"""
import collections, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
table = sys.argv[2] if len(sys.argv) > 2 else ROOT / "docs/ja/対訳表.tsv"

need = collections.Counter()
for l in open(table, encoding="utf-8").read().split("\n")[1:]:
    c = l.split("\t")
    if len(c) > 1:
        need.update(x for x in re.sub(r"\\x[0-9A-Fa-f]{2}", "", c[1]) if ord(x) > 0x7E)

have, size, bad = set(), {}, 0
for l in open(sys.argv[1], encoding="utf-8", errors="replace"):
    l = l.rstrip("\r\n")
    if l.startswith("#"):
        print(l)
        continue
    f = l.split(" ")
    if len(f) > 3 and f[3] == "BAD":
        bad += 1
    elif len(f) >= 9 and len(f[8]) == 1:
        have.add(f[8])
        size[f[8]] = tuple(map(int, f[3:8]))

miss = [c for c, _ in need.most_common() if c not in have]
ja = [size[c] for c in size if ord(c) >= 0x3000]
print(f"読めた文字: {len(have)}、壊れた項目: {bad}")
print(f"必要な文字: {len(need)} 種類、ある: {len(need) - len(miss)}、ない: {len(miss)}")
if ja:
    for i, n in enumerate(("幅 w", "高さ h", "送り幅 adv", "xo", "yo")):
        v = [s[i] for s in ja]
        print(f"日本語の字の {n}: {min(v)}〜{max(v)}（多い値: {collections.Counter(v).most_common(3)}）")
print("ない文字（よく使う順）:", "".join(miss))
