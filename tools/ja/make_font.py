#!/usr/bin/env python3
"""対訳表で使う文字だけの日本語フォント (data/fonts/mplus23.mjf, mplus32.mjf) を作る。

使い方（Pillow が要る。.toolchain/venv/bin/pip install pillow）:
  .toolchain/venv/bin/python tools/ja/make_font.py [--ttf MPLUS1-Regular.ttf]

元のフォントは M+ FONTS (OFL 1.1)。--ttf を省くと .toolchain/mplus/ を使い、無ければ
公式の配布元から取る。版は下の COMMIT と SHA256 で固定する。訳を直したら作り直す。

MJF 形式（数字はリトルエンディアン）:
  0  "MLJF"
  4  u8  版 (1)
  5  u8  高さ
  6  u8  1行のバイト数 = (高さ+7)/8
  7  u8  0
  8  u16 字の数 N
  10 u16 0
  12 u32 CRC-32（この4バイトを除くファイル全体）
  16 u16 文字コード[N]（Unicode、小さい順）
     u8  文字送り[N]
     u8  字の絵[N][高さ][1行のバイト数]（左の点が下位ビット。RBF と同じ）
"""
import argparse, hashlib, pathlib, re, struct, sys, urllib.request, zlib

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[2]
COMMIT = "8db1ad86ad017f9ec84cd6331f45674286c734de"
URL = f"https://raw.githubusercontent.com/coz-m/MPLUS_FONTS/{COMMIT}/fonts/MPLUS1/ttf/MPLUS1-Regular.ttf"
SHA256 = "2870f800e7fe354ac532eb69f2431ec9f7139759ed8a601b58dba54c73b351a4"
EXTRA = "日本語"     # 対訳表に無くても入れる字（表示テスト用）
ARROWS = "→⇔"       # M+ FONTS に無いので、このスクリプトで線を引いて作る字
# 高さ: (字の大きさ, 上から数えたベースライン)。全部の字が高さに収まる値
SIZES = {23: (22, 20), 32: (30, 27)}


def table_chars():
    chars = set(EXTRA)
    for line in (ROOT / "docs/ja/対訳表.tsv").read_text("utf-8").split("\n")[1:]:
        if line:
            chars |= set(re.sub(r"\\x[0-9A-Fa-f]{2}", "", line.split("\t")[1]))
    return sorted(c for c in chars if ord(c) > 0x7E)


def draw_arrow(d, ch, x, baseline, em):
    """字の幅 em の矢印を描く。まん中の高さは漢字に合わせる"""
    y, l, r, a = baseline - round(em * 0.38), x + 1, x + em - 2, em // 4
    lines = [(r, y, r - a, y - a), (r, y, r - a, y + a)]
    if ch == "→":
        lines += [(l, y, r, y)]
    else:
        lines += [(l, y, l + a, y - a), (l, y, l + a, y + a),
                  (l + 3, y - 3, r - 3, y - 3), (l + 3, y + 3, r - 3, y + 3)]
    for p in lines:
        d.line(p, fill=1)
        if em >= 30:                        # 32px は線を2点の太さにそろえる
            d.line((p[0], p[1] + 1, p[2], p[3] + 1), fill=1)


def glyph(font, ch, height, baseline):
    """1ビットの絵と文字送りを返す。はみ出す字があれば止める"""
    pad = 32
    im = Image.new("1", (height + 2 * pad, height + 2 * pad), 0)
    d = ImageDraw.Draw(im)
    d.fontmode = "1"
    if ch in ARROWS:
        draw_arrow(d, ch, pad, pad + baseline, font.size)
    else:
        d.text((pad, pad + baseline), ch, font=font, fill=1, anchor="ls")
    box = im.getbbox()
    if not box:
        sys.exit(f"絵が空の字: {ch}")
    left, top, right, bottom = (v - pad for v in box)
    x0 = min(left, 0)                       # 左に1点はみ出す字は右へずらす
    adv = max(font.size if ch in ARROWS else round(font.getlength(ch)), right - x0)
    stride = (height + 7) // 8
    if top < 0 or bottom > height or adv > stride * 8:
        sys.exit(f"{height}px に収まらない字: {ch} {left, top, right, bottom}")
    px = im.load()
    out = bytearray(stride * height)
    for y in range(height):
        for x in range(adv):
            if px[pad + x0 + x, pad + y]:
                out[y * stride + x // 8] |= 1 << (x % 8)
    return bytes(out), adv


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ttf", type=pathlib.Path, default=ROOT / ".toolchain/mplus/MPLUS1-Regular.ttf")
    ap.add_argument("--out", type=pathlib.Path, default=ROOT / "data/fonts")
    a = ap.parse_args()
    if not a.ttf.exists():
        a.ttf.parent.mkdir(parents=True, exist_ok=True)
        a.ttf.write_bytes(urllib.request.urlopen(URL).read())
    if hashlib.sha256(a.ttf.read_bytes()).hexdigest() != SHA256:
        sys.exit(f"元のフォントが決めた版と違います: {a.ttf}")

    chars = table_chars()
    if ord(chars[-1]) > 0xFFFF:
        sys.exit(f"U+FFFF より上の字は入れられません: {chars[-1]}")
    for height, (em, baseline) in SIZES.items():
        font = ImageFont.truetype(str(a.ttf), em, layout_engine=ImageFont.Layout.BASIC)
        # 元のフォントに無い字は .notdef と同じ絵になる
        notdef = glyph(font, "\U000F0000", height, baseline)
        glyphs = [glyph(font, c, height, baseline) for c in chars]
        missing = [c for c, g in zip(chars, glyphs) if g == notdef]
        if missing:
            sys.exit("元のフォントに無い字: " + "".join(missing))
        head = struct.pack("<4sBBBBHH", b"MLJF", 1, height, (height + 7) // 8, 0, len(chars), 0)
        body = (struct.pack(f"<{len(chars)}H", *map(ord, chars))
                + bytes(adv for _, adv in glyphs) + b"".join(bits for bits, _ in glyphs))
        path = a.out / f"mplus{height}.mjf"
        path.write_bytes(head + struct.pack("<I", zlib.crc32(head + body)) + body)
        print(f"{path}: {len(chars)} 字、{path.stat().st_size} バイト")


if __name__ == "__main__":
    main()
