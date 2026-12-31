#ifndef _ja_font_h_
#define _ja_font_h_

/* 日本語フォントを ML/FONTS から読み込み、fontspec の RBF フォントに組み合わせる。
 * 成功なら 0、だめなら画面に出せる英語の理由を返す (そのとき日本語は四角い印になる)。
 * 読み込み済みなら何もせず 0 を返す。 */
const char *ja_font_load(int fontspec);

/* メモリを返す。このフォントで日本語を描いているタスクが無いときに呼ぶ */
void ja_font_unload(int fontspec);

/* 読み込んだ字の数と使っているメモリ (バイト)。読み込んでいなければどちらも 0 */
void ja_font_info(int fontspec, int *chars, int *bytes);

#endif
