#!/usr/bin/env python3
"""5D2.212 のビルドに実際に入るメニューの文字列を抜き出す。

ビルドのログにあるコンパイル命令を、プリプロセス (-E) だけに変えて順に実行するので、
#if や FEATURE_ で入らないものは出てこない。

使い方:
  build_tools/build_5d2_macos.sh clean
  build_tools/build_5d2_macos.sh > .toolchain/build.log 2>&1
  tools/ja/extract_menu.py .toolchain/build.log > .toolchain/menu_strings.tsv

出力 (TSV): 英語 / 種類 / ファイル:行 / 印
"""
import os, re, shlex, subprocess, sys

ROOT = os.path.realpath(os.path.join(os.path.dirname(__file__), "../.."))
CAM = os.path.join(ROOT, "platform/5D2.212")

TOKEN = re.compile(r'''
    (?P<line>^\#\s+(\d+)\s+"([^"]*)".*$)
  | (?P<str>"(?:\\.|[^"\\])*")
  | (?P<chr>'(?:\\.|[^'\\])*')
  | (?P<id>[A-Za-z_]\w*)
  | (?P<num>\.?\d[\w.]*)
  | (?P<nl>\n)
  | (?P<op>->|[^\s\w])
''', re.X | re.M)

FIELD = {"name": "項目名", "help": "説明", "help2": "説明2"}
INFO = {"name": "項目名(動的)", "value": "値(動的)", "short_name": "短い名前(動的)",
        "short_value": "短い値(動的)", "rinfo": "右側の表示(動的)",
        "help": "説明(動的)", "warning": "警告(動的)"}


def commands(log):
    """(作業フォルダ, 引数) を返す。モジュールは、zip に入るものだけ。"""
    included = {l.strip() for l in open(os.path.join(CAM, "modules.included"))
                if l.strip() and not l.startswith("#")}
    seen = set()
    for line in open(log, errors="replace"):
        if "arm-none-eabi-gcc " not in line or " -c " not in line:
            continue
        args = shlex.split(line.strip())
        src = args[args.index("-o") + 2] if "-o" in args and args[args.index("-o") + 2].endswith(".c") \
            else next((a for a in args if a.endswith(".c")), None)
        if not src or "tcc" in os.path.basename(src):
            continue
        mod = next((a[len("-DMODULE_NAME="):] for a in args if a.startswith("-DMODULE_NAME=")), None)
        if mod:
            if mod not in included:
                continue
            cwd = module_dir(mod)
        elif any(a.startswith("-DCONFIG_5D2=") for a in args):
            cwd = CAM
        else:
            continue
        key = (cwd, src)
        if key in seen:
            continue
        seen.add(key)
        # 出力先と依存ファイルの指定を外し、-E にする
        out, skip = [], False
        for a in args:
            if skip:
                skip = False
            elif a in ("-o", "-u"):
                skip = True
            elif a in ("-c", "-MP", "-MD") or a.startswith("-Wp,"):
                pass
            else:
                out.append(a)
        yield cwd, out[:1] + ["-E"] + out[1:], src


def module_dir(mod):
    for d, dirs, files in os.walk(os.path.join(ROOT, "modules")):
        dirs[:] = [x for x in dirs if x != "build"]
        if os.path.basename(d) == mod and "Makefile" in files:
            return d
    sys.exit("モジュールのフォルダがありません: " + mod)


def tokens(text, cwd):
    f, n = "?", 0
    for m in TOKEN.finditer(text):
        k = m.lastgroup
        if m.group("line"):
            n = int(m.group(2)) - 1
            f = m.group(3)
        elif m.group("nl"):
            n += 1
        else:
            kind = next(g for g in ("str", "chr", "id", "num", "op") if m.group(g))
            path = f if f.startswith("<") else os.path.relpath(os.path.realpath(os.path.join(cwd, f)), ROOT)
            yield kind, m.group(kind), "%s:%d" % (path, n)


def strings(tk, i, end):
    """tk[i:end] の文字列リテラルを、隣り合うものはつないで返す"""
    out = []
    while i < end:
        if tk[i][0] == "str":
            s, loc = "", tk[i][2]
            while i < end and tk[i][0] == "str":
                s += tk[i][1][1:-1]
                i += 1
            out.append((s, loc))
        else:
            i += 1
    return out


def match(tk, i):
    """tk[i] の開きカッコに対応する閉じカッコの位置"""
    depth = 0
    for j in range(i, len(tk)):
        if tk[j][1] in ("(", "{", "[") and tk[j][0] == "op":
            depth += 1
        elif tk[j][1] in (")", "}", "]") and tk[j][0] == "op":
            depth -= 1
            if depth == 0:
                return j
    return len(tk)


def split_args(tk, i, j):
    """カッコの中 tk[i+1:j] を、一番外のカンマで区切る"""
    out, depth, start = [], 0, i + 1
    for k in range(i + 1, j):
        t = tk[k]
        if t[0] != "op":
            continue
        if t[1] in "({[":
            depth += 1
        elif t[1] in ")}]":
            depth -= 1
        elif t[1] == "," and depth == 0:
            out.append((start, k))
            start = k + 1
    out.append((start, j))
    return out


def scan(tk, emit):
    val = [t[1] for t in tk]
    # 選択肢に使われる文字列の配列
    arrays = {}
    for i in range(len(tk) - 4):
        if tk[i][0] == "id" and val[i + 1] == "[":
            j = match(tk, i + 1)
            if j + 2 < len(tk) and val[j + 1] == "=" and val[j + 2] == "{":
                arrays[val[i]] = (j + 2, match(tk, j + 2))

    # struct menu_entry の初期化子の範囲
    ranges = []
    i = 0
    while i < len(tk) - 3:
        if val[i] == "struct" and val[i + 1] == "menu_entry":
            j = i + 2
            while j < len(tk) and val[j] not in ("{", ";", ",", "(") and j < i + 14:
                j += 1
            if j < len(tk) and val[j] == "{" and val[j - 1] in ("=", ")"):
                e = match(tk, j)
                ranges.append((j, e))
        i += 1
    done = set()
    for a, b in ranges:
        for i in range(a, b):
            if i in done or val[i] != "." or val[i + 2] != "=" or val[i - 1] not in ("{", ","):
                continue
            done.add(i)
            f = val[i + 1]
            # 値の終わり
            depth, e = 0, i + 3
            while e < b and not (depth == 0 and val[e] in (",", "}") and tk[e][0] == "op"):
                if tk[e][0] == "op":
                    depth += val[e] in ("(", "{", "[")
                    depth -= val[e] in (")", "}", "]")
                e += 1
            if f in FIELD:
                ph = ""
                if f == "name":     # 同じ項目が placeholder か
                    k = i
                    while k < b and val[k] != "}":
                        if val[k] == "placeholder":
                            ph = "予約枠"
                        k += 1
                ss = strings(tk, i + 3, e)
                for s, loc in ss:
                    emit(s, FIELD[f], loc, ph)
                if not ss:
                    emit("<" + " ".join(val[i + 3:e]) + ">", FIELD[f] + "(変数)", tk[i][2], "変数")
            elif f == "choices":
                ss = strings(tk, i + 3, e)
                if not ss:
                    ids = [v for v in val[i + 3:e] if v in arrays]
                    for v in ids:
                        ss += strings(tk, *arrays[v])
                    if not ids:
                        emit("<" + " ".join(val[i + 3:e]) + ">", "選択肢(変数)", tk[i][2], "変数")
                for s, loc in ss:
                    emit(s, "選択肢", loc, "")

    for i in range(len(tk) - 2):
        if val[i + 1] != "(" or tk[i][0] != "id":
            continue
        fn = val[i]
        if fn in ("menu_add", "menu_find_by_name"):
            args = split_args(tk, i + 1, match(tk, i + 1))
            for s, loc in strings(tk, *args[0]):
                emit(s, "タブ名", loc, "")
        elif fn == "snprintf":
            args = split_args(tk, i + 1, match(tk, i + 1))
            a0 = val[args[0][0]:args[0][1]]
            if a0 == ["warning"]:       # menu.c の共通の警告
                a0 = ["info", "->", "warning"]
            if len(args) >= 3 and a0[:2] == ["info", "->"] and a0[2] in INFO:
                for s, loc in strings(tk, *args[2]):
                    emit(s, INFO[a0[2]], loc, "書式")
                for a in args[3:]:
                    for s, loc in strings(tk, *a):
                        emit(s, INFO[a0[2]], loc, "部品")


def main():
    rows = {}

    def emit(s, kind, loc, mark):
        if s:
            rows.setdefault((s, kind, mark), []).append(loc)

    n = 0
    for cwd, cmd, src in commands(sys.argv[1]):
        r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, errors="replace")
        if r.returncode:
            sys.exit("%s: %s" % (src, r.stderr[:500]))
        scan(list(tokens(r.stdout, cwd)), emit)
        n += 1

    # モジュールの名前と一行説明 (README.rst から作られ、Modules タブに出る)
    for line in open(os.path.join(CAM, "modules.included")):
        mod = line.strip()
        if not mod or mod.startswith("#"):
            continue
        p = os.path.join(module_dir(mod), "README.rst")
        lines = open(p, encoding="utf-8").read().split("\n")
        rel = os.path.relpath(p, ROOT)
        emit(lines[0].strip(), "モジュール名", rel + ":1", "")
        for k, l in enumerate(lines):
            if l.startswith(":Summary:"):
                emit(l[9:].strip(), "モジュール説明", "%s:%d" % (rel, k + 1), "")

    for (s, kind, mark), locs in rows.items():
        print("\t".join([s, kind, " ".join(dict.fromkeys(locs)), mark]))
    print("%d ファイル, %d 行" % (n, len(rows)), file=sys.stderr)


if __name__ == "__main__":
    main()
