# magiclantern-ja

Canon EOS 5D Mark II（ファームウェア **2.1.2**）の Magic Lantern を日本語化する。対象は `platform/5D2.212` だけ。
いまは第1段階: 内蔵フォント (BFNT) に日本語があるかを実機で確かめるテスト版（`platform/5D2.212/bfnt_test.c`、手順は `docs/ja/テスト版の手順.md`）。

## ビルド（macOS / Apple Silicon）

```sh
build_tools/build_5d2_macos.sh          # → platform/5D2.212/build/magiclantern.zip
build_tools/build_5d2_macos.sh clean    # 生成物を消す
```

初回だけ、必要なものを `.toolchain/`（git の対象外）に入れる。sudo は不要。

- `.toolchain/gcc`: Arm GNU Toolchain 13.2.Rel1 の `darwin-arm64-arm-none-eabi.tar.xz` を `--strip-components 1` で展開
  （SHA-256 `39c44f8af42695b7b871df42e346c09fee670ea8dfc11f17083e296ea2b0d279`、展開後 約1GB）
- `.toolchain/venv`: `python3 -m venv .toolchain/venv && .toolchain/venv/bin/pip install docutils`

`doc/cam/*` が無いという `cp` のエラーは無視してよい（元からの動き）。
zip には、ビルドした人のユーザー名とホスト名が入る（`version.bin`）。人に配る前に確かめる。

## 日本語化の資料

- 対訳表: `docs/ja/対訳表.tsv`（元はこのファイル。直したら `tools/ja/check_translation.py` で検査）
- 用語集: `docs/ja/用語集.md`、設計: `docs/ja/日本語表示の設計.md`（表示の実装はまだ）
- 英語の抜き出し: `tools/ja/extract_menu.py`、届いた BFNT.TXT の判定: `tools/ja/check_bfnt.py`

## 決まり

- **upstream には push も投稿もしない**（読むだけ）。upstream は AI が書いた15行程度以上のコードを受け取らない（`LLM_POLICY.md`）
- Canon の ROM・ファームウェアの中身（`ROM0.BIN`、`ROM1.BIN` など）を commit しない
- カメラの設定（プロパティ）やフラッシュに書き込む変更は、先にユーザーに相談する
- `CONFIG_QEMU=y` で作ったものは実機に入れない（固まる）
- カメラやカードへの書き込みはユーザーが行う
