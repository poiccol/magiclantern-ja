# Magic Lantern 日本語版 + Soup Engine（Canon EOS 5D Mark II 専用）

**Canon EOS 5D Mark II（ファームウェア 2.1.2 専用）** 向けに、Magic Lantern のメニュー本体を日本語化し、さらにカメラ内フィルムシミュレーションモジュール **Soup Engine（36 種のフィルム）** をソースから組み込み・日本語化した非公式ビルドです。

| 日本語メニュー | Soup フィルム設定 | フィルム選択画面（ピッカー） |
|---|---|---|
| ![日本語メニュー](docs/ja/画像/menu-ja-expo-qemu.png) | ![Soup フィルム設定](docs/ja/画像/soup-submenu-ja-qemu.png) | ![フィルム選択画面](docs/ja/画像/soup-picker-ja-qemu.png) |

> **⚠️ 重要（必ずお読みください）**
> - **対象機種は Canon EOS 5D Mark II（ファームウェア 2.1.2）専用です。** ほかの機種や別のファームウェアバージョンでは絶対に使用しないでください。
> - **非公式・無保証（自己責任）です。** Magic Lantern および Soup Engine は Canon 公式ソフトではありません。利用によって生じたいかなる損害についても保証はありません（GPL v2 第 11・12 条）。大切な撮影には使用しないでください。
> - **本家プロジェクトへ問い合わせないでください。** 本ビルドに関する不具合・質問を本家 Magic Lantern や本家 Soup Engine へ持ち込まないでください。

---

## 主な特徴

- **Magic Lantern メニュー本体の日本語表示**
  - M+ FONTS を 1 ビット変換した軽量フォント（`ML/fonts/mplus23.mjf`・`mplus32.mjf`）とバイナリ辞書（`ML/lang/ja.mjl`）により、5D Mark II の液晶でくっきり読める日本語メニューを表示します。
  - **`設定` → `表示言語`** でいつでも **日本語 ⇄ English** を即座に切り替えられます。設定はカード上の `ML/SETTINGS` のみに保存され、カメラ本体の設定やフラッシュへ不要な書き込みは行いません。
  - フォントや辞書が無い・破損している場合は安全に英語表示へフォールバックします。
- **Soup Engine（`soup.mo`）組み込み・36 種フィルム同梱**
  - [jiijii0/soup-engine](https://github.com/jiijii0/soup-engine) の 5D Mark II 版をベースに、本日本語版ツリー（拡大バッファー版 `menu.h`・`5D2_212.sym`）に合わせてソースからビルドしています。
  - `モジュール` タブ・`撮影 > Soup フィルム` メニュー・フィルム選択画面（ピッカー）の操作案内・現像進捗バッジ・再生切替案内を日本語化（`表示言語: English` にすると即座に英語へ戻ります）。
  - **36 種のフィルム名（`ACROS`, `CLASSIC CHROME`, `CLASSIC NEG`, `PORTRA`, `VELVIA`, `TRI-X 400` 等）は写真用語として見やすい英語のまま**残しています。
  - 元の RAW（`.CR2`）や JPEG は一切書き換えません。現像したフィルム画像はカード上の `FILM/xxxCANON/FLM_nnnn.JPG` に別保存されます。

---

## ダウンロード

[GitHub Releases](../../releases) から最新の配布 zip をダウンロードしてください。

- 最新ファイル: `magiclantern-5D2.212-ja-soup-27dca4424.zip`
- SHA-256: `644ebce1083a310584450c509f7ad22d7b336d6b762ef1a2b55285e929f517c6`

---

## 導入前の注意点

- **ファームウェアの確認**: カメラのメニューで **Ver. 2.1.2** であることを確認してください。
- **電池**: 満充電の Canon 純正バッテリーを使用し、バッテリーグリップや外付けストロボは外してください。
- **カードの抜き差し**: 電源を切り、カードスロットのふたを開けて **5 秒以上待ってから** カードを抜いてください。
- **初回ブートフラグ設定中の注意**: Canon メニューの「ファームウェア」から `ML-SETUP.FIR` を実行している最中（画面に文字が出てランプが点滅している間）や、60 秒カウントダウンの残り 10 秒以下・アンインストール表示中は **絶対に電源を切ったり電池を抜いたりしないでください**。
- **カード初期化と `autoexec.bin`**: ブートフラグが付いたカードから `autoexec.bin` だけを消すと起動時に固まります（固まった場合は電池を抜いてください）。通常起動時に Magic Lantern を読み込まずに起動したいときは、**SET を押しながら電源 ON** します。

---

## 導入手順・更新手順

### すでに Magic Lantern を導入済みのカードを更新する場合

**カメラの「ファームウェア」更新やカード初期化は不要です。** 詳細は **[docs/ja/更新の手順.md](docs/ja/更新の手順.md)** をご覧ください。

> **注意**: `ML` フォルダを丸ごと置き換えると既存の設定（`ML/SETTINGS`）が消えます。手順書のとおり対象ファイルのみ追加・上書きしてください。

### 初めて Magic Lantern を導入する場合（新規導入）

1. **カードの準備**: 32GB 以下の CF カードを用意し、モードダイヤル **M** にして **カメラ本体で初期化** します（写真は先にパソコンへ退避してください）。
2. **ファイルコピー**: ダウンロードした zip を展開し、中身（`autoexec.bin`、`ML-SETUP.FIR`、`ML` フォルダ）をすべて CF カードの最上位へコピーし、安全に取り出します。
3. **初回のみブートフラグ設定**:
   - カメラにカードを入れ、モードダイヤル **M** で電源を入れます。
   - Canon メニューの「ファームウェア」から更新を開始します（`ML-SETUP.FIR` が起動します）。
   - 画面に **`Done!`** と **`Please restart your camera.`** が出たら、60 秒のカウントダウンが終わる前に **すぐ電源を切って入れ直します**（0 になるとアンインストールが始まります）。
4. **ROM バックアップ完了を待つ**:
   - 初回起動時にカメラの ROM 控えが `ML/LOGS/ROM0.BIN`・`ROM1.BIN`（各 16,777,216 バイト）として自動保存されます。アクセスランプが完全に消えるまで 2〜3 分待ち、パソコンへコピーして大切に保管してください（Canon の著作物のため公開禁止）。
5. **動作確認**:
   - ライブビューを切った状態で **ゴミ箱ボタン** を押すと、Magic Lantern の日本語メニューが開きます。

---

## Soup Engine の有効化と使い方

初期状態では `soup.mo` は OFF です。以下の手順で有効化します。

1. **ゴミ箱ボタン** で ML メニューを開き、上ダイヤルで **`モジュール`** タブへ移動します。
2. 後ろダイヤルで **`soup.mo`** を選び、**SET** を押して **`ON、読み込む`** にします。
3. カメラの電源を一度切り、5 秒ほど待ってから **再起動** します。
4. 再起動後、`モジュール` タブに **`soup | OK | Soup フィルム`** と緑丸で表示されていれば有効化完了です。
5. **フィルムを選んで撮影する**:
   - ライブビュー OFF の撮影画面で **SET**（C.Fn IV-3 が `0: 通常` の場合）、または ML メニューの **`撮影` → `Soup フィルム`** で **SET** を押すと、フィルム選択画面（ピッカー）が開きます。
   - ダイヤルまたはマルチコントローラー左右で 36 種のフィルムを切り替え、**INFO** でお気に入り登録（`*` 印）、**SET** で決定します（同時にフィルム現像が ON になります）。
   - 通常どおり撮影すると、右上のオレンジ色進捗バッジ（`現像 ○%` → `現像完了`）が表示され、カードの `FILM/xxxCANON/FLM_nnnn.JPG` に保存されます（`大きさ: ハーフ` 2800×1872 で約 45 秒、`フル` 5616×3744 で約 2 分）。**`現像完了` が出るまで電源を切らないでください。**
   - 再生モードで写真を開いて **SET** を押すと、元画像とフィルム版を切り替えられます。

### 英語表示へ戻す・アンインストールする

- **英語へ戻す**: `設定` タブ一番上の **`表示言語`** で **SET** を押して `English` にします（いつでも日本語へ戻せます）。
- **Soup Engine だけ外す**: `モジュール` タブで `soup` を OFF にして再起動するか、カードの `ML/SETTINGS/soup.en` を削除します。
- **Magic Lantern を完全にアンインストールする**: **必ずカメラ側を先** に解除します（カードを入れた状態で「ファームウェア」更新を実行し、60 秒カウントダウンを触らずに 0 まで待ち、`Magic Lantern uninstall` → `Disabling boot flag...` → `Done!` を確認後に再起動）。そのあとでカメラからカードを初期化（「remove ML」を選択）します。

---

## ドキュメント・ソースからのビルド

- [docs/ja/更新の手順.md](docs/ja/更新の手順.md) — 導入済みカードからの更新・Soup 有効化・前の版への戻し方
- [docs/ja/日本語表示の設計.md](docs/ja/日本語表示の設計.md) — 日本語フォント・バイナリ辞書・Soup Engine 組み込みの設計とメモリ実測値
- [docs/ja/用語集.md](docs/ja/用語集.md) / [docs/ja/対訳表.tsv](docs/ja/対訳表.tsv) — 翻訳用語集と全対訳データ
- [docs/ja/テスト版の手順.md](docs/ja/テスト版の手順.md) — 初回導入・アンインストール手順の詳細資料

macOS（Apple Silicon）でのビルド手順は `build_tools/build_5d2_macos.sh`（Arm GNU Toolchain 13.2 + Python `docutils` / `pillow`）を使用します。翻訳・フォント・辞書を編集した場合は以下で再生成・検証できます。

```sh
python3 tools/ja/check_translation.py
python3 tools/ja/make_dict.py
.toolchain/venv/bin/python tools/ja/make_font.py
.toolchain/venv/bin/python tools/ja/test/run.py
JOBS=4 build_tools/build_5d2_macos.sh
```

---

## ライセンスと帰属

本リポジトリおよび配布物には、以下のオープンソースソフトウェア・フォントが含まれます。すべて **無保証（AS IS）** で提供されます。

| コンポーネント | ライセンス | 出典・著作権表示 |
|---|---|---|
| **Magic Lantern** | GNU General Public License v2 | [Magic Lantern](https://magiclantern.fm/) / [reticulatedpines/magiclantern_simplified](https://github.com/reticulatedpines/magiclantern_simplified)（[COPYING](COPYING)） |
| **Soup Engine**（`modules/soup/`・`ML/modules/soup.mo`・`ML/FILM/*.fs`） | GNU General Public License v2 | [jiijii0/soup-engine](https://github.com/jiijii0/soup-engine)（`Canon-EOS-5D-Mark-II`、コミット `81e5fe7607604616b241cf930bf9dedae35780a5`）。原作者・移植者: luigi manga（`@jiijii0`）、`@rebelt2i`（50D）、`@kookueh`（60D）、`@thebakers-club`（7D）、`@zulkiflifauzi`（5D Mark II）。ライセンス全文は [modules/soup/LICENSE](modules/soup/LICENSE) および zip 内 `ML/FILM/SOUPGPL.TXT` に同梱 |
| **M+ FONTS**（`data/fonts/mplus23.mjf`・`mplus32.mjf`） | SIL Open Font License 1.1 | [coz-m/MPLUS_FONTS](https://github.com/coz-m/MPLUS_FONTS) のサブセット変換（改変版）。著作権表示・ライセンス全文は [data/fonts/MPLUSOFL.TXT](data/fonts/MPLUSOFL.TXT) および zip 内 `ML/fonts/MPLUSOFL.TXT` に同梱 |

※ フィルム名称は各商標権者に帰属します。本ビルドに含まれるフィルムルックは近似的な再現です。
