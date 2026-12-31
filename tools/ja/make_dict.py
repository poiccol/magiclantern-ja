#!/usr/bin/env python3
"""docs/ja/対訳表.tsv からバイナリ辞書 (data/lang/ja.mjl) を作る。

使い方:
  python3 tools/ja/make_dict.py [--table docs/ja/対訳表.tsv] [--out data/lang/ja.mjl]

MJL 形式（数字はリトルエンディアン）:
  0  "MLJL"
  4  u8  版 (1)
  5  u8  0, 0, 0
  8  u32 件数 N
  12 u32 文字列プール長 S（バイト）
  16 u32 CRC-32（この4バイトを除くファイル全体）
  20 Entry[N]:
       u32 hash_hi（英語バイト列の FNV-1a 64bit 上位32bit）
       u32 hash_lo（英語バイト列の FNV-1a 64bit 下位32bit）
       u32 offset （文字列プール内のオフセット）
     Entry は (hash_hi, hash_lo) の昇順で並べる（重複なし）。
  20 + 12*N  strings[S]: NUL 終端 UTF-8 文字列（重複は共有、末尾は必ず 0）。
"""
import argparse, pathlib, re, struct, sys, zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
ESC_RE = re.compile(r'\\(x[0-9A-Fa-f]{2}|n|"|\\)')


def decode_tsv_bytes(s: str) -> bytes:
    """TSV のエスケープ（\\n, \\", \\\\, \\xHH）を実行時の C 文字列バイト列へ戻す"""
    out = bytearray()
    pos = 0
    for m in ESC_RE.finditer(s):
        if m.start() > pos:
            out.extend(s[pos:m.start()].encode("utf-8"))
        tok = m.group(1)
        if tok == "n":
            out.append(0x0A)
        elif tok == '"':
            out.append(0x22)
        elif tok == "\\":
            out.append(0x5C)
        else:
            out.append(int(tok[1:], 16))
        pos = m.end()
    if pos < len(s):
        out.extend(s[pos:].encode("utf-8"))
    return bytes(out)


def fnv1a_64(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for b in data:
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--table", type=pathlib.Path, default=ROOT / "docs/ja/対訳表.tsv")
    ap.add_argument("--out", type=pathlib.Path, default=ROOT / "data/lang/ja.mjl")
    a = ap.parse_args()

    lines = a.table.read_text("utf-8").split("\n")
    all_hashes = {}
    entries = []
    pool = bytearray()
    pool_off = {}

    for lineno, line in enumerate(lines[1:], 2):
        if not line:
            continue
        cols = line.split("\t")
        if len(cols) != 6:
            sys.exit(f"{lineno}: 列数が不正 ({len(cols)})")
        en_s, ja_s, state = cols[0], cols[1], cols[2]
        en_b = decode_tsv_bytes(en_s)
        h = fnv1a_64(en_b)
        if h in all_hashes and all_hashes[h] != en_b:
            sys.exit(f"{lineno}: 64bit ハッシュ衝突: {all_hashes[h]!r} vs {en_b!r}")
        all_hashes[h] = en_b

        if state != "訳" or not ja_s:
            continue
        ja_b = decode_tsv_bytes(ja_s)
        if b"\x00" in ja_b:
            sys.exit(f"{lineno}: 訳に NUL バイトが含まれる: {en_s}")
        if ja_b == en_b:
            continue

        if ja_b not in pool_off:
            pool_off[ja_b] = len(pool)
            pool.extend(ja_b)
            pool.append(0)
        entries.append((h >> 32, h & 0xFFFFFFFF, pool_off[ja_b]))

    if not entries:
        sys.exit("訳が1件もありません")

    entries.sort(key=lambda e: (e[0], e[1]))
    for i in range(1, len(entries)):
        if entries[i][:2] == entries[i - 1][:2]:
            sys.exit("ハッシュが重複しています")

    entry_bytes = b"".join(struct.pack("<III", hi, lo, off) for hi, lo, off in entries)
    body = entry_bytes + bytes(pool)
    head = struct.pack("<4sBBBBII", b"MLJL", 1, 0, 0, 0, len(entries), len(pool))
    crc = zlib.crc32(head + body) & 0xFFFFFFFF
    data = head + struct.pack("<I", crc) + body

    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_bytes(data)
    print(f"{a.out}: {len(entries)} 件、文字列プール {len(pool)} バイト、合計 {len(data)} バイト")


if __name__ == "__main__":
    main()
