#ifndef _ja_lang_h_
#define _ja_lang_h_

/* 日本語辞書 (ML/LANG/JA.MJL) と言語切替・メニュー描画時の翻訳 API。
 * 辞書ファイルは tools/ja/make_dict.py で作る。 */

/* 英語文字列 en を日本語へ訳す。
 * メニュー描画中かつ日本語が有効でフォント・辞書が揃っているときだけ訳を返し、
 * それ以外のとき (スクリプトからの値取得、英語設定、読み込み失敗時) は en をそのまま返す。 */
const char *ja_translate(const char *en);

/* メニュー外の直接画面描画向け (モジュールの進捗バッジ・ピッカー等)。
 * 描画中フラグによらず、日本語が有効でフォント・辞書が読み込み済みのときだけ訳を返す。 */
const char *ja_translate_ui(const char *en);

#ifndef T
#define T(s) ja_translate(s)
#endif

/* 文字列に非 ASCII バイト (UTF-8 等) が含まれるか */
int ja_has_non_ascii(const char *s);

/* snprintf 等で末尾が UTF-8 の途中で切れた場合、欠けたバイト列を削る */
void ja_utf8_trim(char *s);

/* メニュー描画中フラグの切替 (menu_sem 保持中のみ 1 にする) */
void ja_lang_set_drawing(int drawing);

/* いま実際に日本語訳を返す状態か (メニュー描画中) */
int ja_lang_active(void);

/* メニュー外の画面描画で日本語表示が使える状態か (日本語有効かつ読み込み済み) */
int ja_lang_ui_active(void);

/* 言語設定の取得・変更 (1 = 日本語, 0 = 英語) */
int ja_lang_get_enabled(void);
void ja_lang_set_enabled(int enabled);

/* 日本語設定が有効なら、フォント (23px/32px) と辞書を一度だけ読み込む */
void ja_lang_ensure_loaded(void);

/* 辞書単体の読み込み・解放 (主にホストテスト用) */
const char *ja_dict_load(void);
void ja_dict_unload(void);

/* 状態取得: 辞書の件数・バイト数・直近のエラー理由 (0 なら正常) */
void ja_lang_info(int *entries, int *bytes, const char **err);

/* Prefs タブに言語切替メニューを登録する */
void ja_lang_menu_init(void);

#endif
