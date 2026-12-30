#!/usr/bin/env python3
"""docs/ja/対訳表.tsv を検査する。

使い方:
  tools/ja/check_translation.py [--menu 抜き出し.tsv] [--chars 文字一覧.txt] [対訳表.tsv]

  --menu   tools/ja/extract_menu.py の出力。対訳表の抜けと余りを調べる
  --chars  日本語訳に使われる ASCII 以外の文字を書き出す

エラー（書式指定・改行・特殊文字・前後の空白のちがい、重複、抜け）があれば終了コード 1。
長さの目安を超えたものは警告だけ。
"""
import argparse, collections, pathlib, re, sys, unicodedata

ROOT = pathlib.Path(__file__).resolve().parents[2]
HEAD = ["英語", "日本語", "状態", "種類", "ファイル:行", "メモ"]
STATES = {"訳", "そのまま", "要確認", "対象外"}
FMT = re.compile(r"%[-+ #0]*[\d*]*(?:\.[\d*]+)?(?:hh|h|ll|l|z)?[diouxXcsfgeEp%]")
ESC = re.compile(r"\\x[0-9A-Fa-f]{2}")
# 種類ごとの長さの目安（全角の字数。半角は 0.5 字）
LIMIT = {"タブ名": 4, "項目名": 11, "項目名(動的)": 11, "選択肢": 10,
         "説明": 30, "説明2": 30, "説明(動的)": 30, "警告(動的)": 30}
# menu.h の MENU_MAX_HELP_LEN / MENU_MAX_WARNING_LEN (100) と MENU_MAX_NAME_LEN /
# MENU_MAX_VALUE_LEN (35)。どれも終端の 0 を含むバイト数
BYTES = {"項目名": 35, "項目名(動的)": 35, "選択肢": 35,
         "説明": 100, "説明2": 100, "説明(動的)": 100, "警告(動的)": 100}


def width(s):
    s = ESC.sub("x", s).replace('\\"', '"')
    return sum(1 if unicodedata.east_asian_width(c) in "WFA" else 0.5 for c in s)


def nbytes(s):
    return len(ESC.sub("x", s).replace('\\"', '"').encode("utf-8")) + 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("table", nargs="?", default=str(ROOT / "docs/ja/対訳表.tsv"))
    ap.add_argument("--menu")
    ap.add_argument("--chars")
    a = ap.parse_args()

    errors, warns, over = [], [], collections.Counter()
    lines = open(a.table, encoding="utf-8").read().split("\n")
    if lines[0].split("\t") != HEAD:
        sys.exit("1行目が列の名前と違います")
    rows, seen = [], {}
    for n, l in enumerate(lines[1:], 2):
        if not l:
            continue
        c = l.split("\t")
        if len(c) != len(HEAD):
            errors.append(f"{n}: 列の数が {len(c)}")
            continue
        en, ja, state, kinds, _, memo = c
        rows.append(c)
        if en in seen:
            errors.append(f"{n}: 重複（{seen[en]} 行目と同じ英語）: {en}")
        seen[en] = n
        if state not in STATES:
            errors.append(f"{n}: 状態が正しくない: {state}")
        if state in ("要確認", "対象外"):
            if ja:
                errors.append(f"{n}: {state}なのに訳がある: {en}")
            if not memo:
                errors.append(f"{n}: {state}の理由がない: {en}")
            continue
        if not ja:
            errors.append(f"{n}: 訳が空: {en}")
            continue
        if state == "そのまま" and en != ja:
            errors.append(f"{n}: 「そのまま」なのに違う: {en}")
        # 動的でない文字列は書式として使われないので「2% discharge」などは調べない
        if "動的" in kinds and FMT.findall(en) != FMT.findall(ja):
            errors.append(f"{n}: 書式指定が違う: {en} → {ja}")
        # 書式指定でない % は、書式つきの文字列では誤り
        if "書式指定つき" in memo and FMT.sub("", ja).count("%") != FMT.sub("", en).count("%"):
            errors.append(f"{n}: 余分な %: {ja}")
        if en.count("\\n") != ja.count("\\n"):
            errors.append(f"{n}: 改行の数が違う: {en} → {ja}")
        if sorted(ESC.findall(en)) != sorted(ESC.findall(ja)):
            errors.append(f"{n}: 特殊文字が違う: {en} → {ja}")
        if "つなぐ部品" in memo and (en[-1:] == " ") != (ja[-1:] == " "):
            warns.append(f"{n}: 部品の末尾の空白が違う: 「{en}」→「{ja}」")
        for k in kinds.split("・"):
            for part in ja.split("\\n"):
                if k in LIMIT and width(part) > LIMIT[k]:
                    over[k] += 1
                    warns.append(f"{n}: {k}が長い（{width(part):g} 字、目安 {LIMIT[k]}）: {part}")
                if k in BYTES and nbytes(part) > BYTES[k]:
                    over[k + " バイト"] += 1

    # 同じ日本語になった項目名（名前で探す処理には英語を使うので、誤りではない）
    names = collections.defaultdict(list)
    for en, ja, state, kinds, _, _ in rows:
        if state == "訳" and "項目名" in kinds.split("・"):
            names[ja].append(en)
    for ja, ens in names.items():
        if len(ens) > 1:
            warns.append(f"項目名の訳が同じ: {ja} ← {' / '.join(ens)}")

    if a.menu:
        menu = {l.split("\t")[0] for l in open(a.menu, encoding="utf-8").read().split("\n") if l}
        errors += [f"抜け: {s}" for s in sorted(menu - set(seen))]
        errors += [f"余り（抜き出しに無い）: {s}" for s in sorted(set(seen) - menu)]

    chars = collections.Counter(c for r in rows for c in ESC.sub("", r[1]) if ord(c) > 0x7E)
    group = collections.Counter()
    for c in chars:
        name = unicodedata.name(c, "")
        group["ひらがな" if "HIRAGANA" in name else "カタカナ" if "KATAKANA" in name
              else "漢字" if "CJK UNIFIED" in name else "記号など"] += 1
    if a.chars:
        open(a.chars, "w", encoding="utf-8").write("".join(sorted(chars)) + "\n")

    for w in warns:
        print("警告", w)
    for e in errors:
        print("エラー", e)
    print("件数:", len(rows), dict(collections.Counter(r[2] for r in rows)))
    print("長さの目安を超えた数:", dict(over))
    print("ASCII 以外の文字の種類:", len(chars), dict(group))
    print("エラー", len(errors), "件、警告", len(warns), "件")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
