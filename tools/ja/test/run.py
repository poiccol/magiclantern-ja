#!/usr/bin/env python3
"""日本語の描画と読み込みを Mac 上で確かめる（UBSan と保護ページつき）。

使い方: .toolchain/venv/bin/python tools/ja/test/run.py [--png 出力フォルダー]

1. 英字と ML の記号: 変更前 (BASE) の rbf_font.c と、画面と戻り値が同じか比べる
2. 日本語: UTF-8 の境界値、壊れたファイル、メモリ不足、テスト画面のボタン
--png を付けると、テスト画面の見た目を PNG にする（Pillow が要る。色は目安）。
"""
import argparse, pathlib, re, shutil, subprocess, tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BASE = "3f6ab1a79"          # 日本語の処理を足す前の commit
CC = ["cc", "-std=gnu11", "-g", "-O1", "-w", "-funsigned-char",
      "-fsanitize=undefined", "-fno-sanitize-recover=all"]


def defines(path, pattern):
    """ヘッダーから #define を取り出す。同じ名前は最後のものを使う"""
    text = path.read_text().replace("\\\n", " ")
    found = {}
    for m in re.finditer(r"^[ \t]*#define[ \t]+(" + pattern + r")\b.*$", text, re.M):
        found[m[1]] = m[0].strip()
    return "\n".join(found.values()) + "\n"


def strip(text):
    return re.sub(r'^#include "(?!ja_font\.h|ja_lang\.h).*\n', "", text, flags=re.M)


def prepare(d, rbf_c, rbf_h):
    d.mkdir()
    for f in ("host.h", "host.c", "draw_ascii.c", "ja.c"):
        shutil.copy(HERE / f, d)
    (d / "bmp_defs.h").write_text(defines(
        ROOT / "src/bmp.h", r"(?:FONT|SHADOW|COLOR|SYM|NO_BG|MAX_DYN|BMP_[WHV]|BMPPITCH|BMP_HDMI)\w*"))
    (d / "rbf_font.h").write_text(rbf_h)
    (d / "rbf_font.c").write_text('#include "host.h"\n' + strip(rbf_c))


def run(*cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, timeout=600, **kw)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png", type=pathlib.Path)
    a = ap.parse_args()

    old = lambda p: subprocess.check_output(["git", "-C", ROOT, "show", f"{BASE}:{p}"], text=True)
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t)
        fonts = t / "ML/FONTS"
        fonts.mkdir(parents=True)
        for f in (ROOT / "data/fonts").iterdir():
            if f.is_file():
                shutil.copy(f, fonts / f.name.upper())
        # _load_fonts は "term12.RBF" の形で開く。大文字と小文字を区別するディスクでも動くように
        for f in (ROOT / "data/fonts").glob("*.rbf"):
            shutil.copy(f, fonts / (f.stem + ".RBF"))
        lang = t / "ML/LANG"
        lang.mkdir(parents=True)
        shutil.copy(ROOT / "data/lang/ja.mjl", lang / "JA.MJL")

        new_c, new_h = ((ROOT / f"src/rbf_font.{x}").read_text() for x in "ch")
        prepare(t / "new", new_c, new_h)
        prepare(t / "old", old("src/rbf_font.c"), old("src/rbf_font.h"))
        prepare(t / "ja", new_c, new_h)
        n = t / "ja"
        (n / "ja_font.h").write_text((ROOT / "src/ja_font.h").read_text())
        (n / "ja_font.c").write_text('#include "host.h"\n' + strip((ROOT / "src/ja_font.c").read_text()))
        (n / "ja_lang.h").write_text((ROOT / "src/ja_lang.h").read_text())
        (n / "ja_lang.c").write_text(strip((ROOT / "src/ja_lang.c").read_text()))
        test = strip((ROOT / "platform/5D2.212/ja_test.c").read_text())
        (n / "ja_test.c").write_text(test)
        (n / "samples.h").write_text(re.search(r"static void draw_samples\(\)\n(\{.*?\n\})", test, re.S)[1])
        (n / "bgmt_defs.h").write_text(defines(ROOT / "platform/5D2.212/gui.h", r"BGMT_\w+"))
        with open(n / "rbf_font.c", "a") as f:
            f.write("\nint ja_find_test(font *f, int ch) { return ja_find(f->ja, ch); }\n")

        def ascii_test(name):
            run(*CC, "rbf_font.c", "host.c", "draw_ascii.c", "-o", "ascii", cwd=t / name)
            return run(t / name / "ascii", cwd=t, stdout=subprocess.PIPE, text=True).stdout

        def ja_test():
            # 壊れたファイルを置いて試すので、フォントは別の場所に写したものを使う
            shutil.copytree(t / "ML", n / "ML")
            run(*CC, "rbf_font.c", "ja_font.c", "host.c", "ja.c", "-o", "ja", cwd=n)
            run(n / "ja", t, cwd=n)

        # 3つは互いに関係ないので同時に動かす
        with ThreadPoolExecutor(3) as pool:
            jobs = [pool.submit(ascii_test, "old"), pool.submit(ascii_test, "new"), pool.submit(ja_test)]
            out = [j.result() for j in jobs]
        assert len(out[0].splitlines()) == 3000
        assert out[0] == out[1], "英字の表示が変わった"
        print("英字と記号: 変更前と同じ（60000 件）")

        if a.png:
            from PIL import Image
            pal = {0: (0, 0, 0), 1: (255, 255, 255), 2: (0, 0, 0), 6: (0, 220, 0), 8: (230, 0, 0), 15: (255, 230, 0)}
            a.png.mkdir(parents=True, exist_ok=True)
            for name in ("ok", "nofont"):
                im = Image.frombytes("P", (720, 480), (t / f"{name}.raw").read_bytes())
                im.putpalette([v for i in range(256) for v in pal.get(i, (255, 0, 255))])
                path = a.png / f"japanese-test-{name}.png"
                im.convert("RGB").save(path)
                print(path)


if __name__ == "__main__":
    main()
