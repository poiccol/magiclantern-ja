/** \file
 * Canon ビットマップフォント (BFNT) の確認用テスト。
 *
 * Debug メニューの "Canon font test" を選んだときだけ動く。
 * ROM は読むだけ。カメラの設定 (プロパティ) やフラッシュには書き込まない。
 * カードには ML/LOGS/BFNT.TXT だけを書き出す。
 *
 * ML メニューを開いたまま、再描画だけを止めて上に描く (modules/arkanoid と同じ方式)。
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include "dryos.h"
#include "bmp.h"
#include "menu.h"
#include "gui.h"
#include "tasks.h"
#include "bfnt_test.h"

#define DUMP_FILE "ML/LOGS/BFNT.TXT"

/* 文字コード表の長さ。表は [codes][offsets][bitmaps] の順に隙間なく並ぶ前提 */
#define NUM_CHARS ((int)((BFNT_BITMAP_OFFSET - BFNT_CHAR_CODES) / 4))

/* ROM0 領域の終わり (0xF8000000 からは ROM1) */
#define ROM0_END 0xF8000000u

#define GLYPH_HEADER 10     /* uint16_t x 5 */
#define MAX_GLYPH_W 100
#define MAX_GLYPH_H 50

/* 1ページの並び: 720x480 の画面に 10 x 7 文字 */
#define COLS 10
#define ROWS 7
#define CELL_W 72
#define CELL_H 62
#define GRID_Y 24
#define PER_PAGE (COLS * ROWS)

/* ページ 0 = 集計, 1 = 見本, 2 以降 = 文字の一覧 */
#define FIRST_CHAR_PAGE 2
#define NUM_PAGES (FIRST_CHAR_PAGE + (NUM_CHARS + PER_PAGE - 1) / PER_PAGE)

struct glyph
{
    int w, h;       /* ビットマップの大きさ */
    int adv;        /* 文字送り */
    int xo, yo;     /* 描画位置のずれ */
    const uint8_t *bits;
};

/* 文字コード表の並びの候補。どれが正しいかは実機で確かめる */
enum { ENC_UTF8_BE, ENC_UTF8_LE, ENC_UCS, NUM_ENC };
static const char * const enc_names[NUM_ENC] = {
    "UTF-8 packed (E38182)", "UTF-8 swapped (8281E3)", "Unicode (3042)"
};

struct stats { int ascii, hira, kata, kanji, other; };

extern int menu_redraw_blocked;

static volatile int running = 0;
static volatile int quit = 0;
static volatile int page = 0;
static volatile int dirty = 0;
static volatile int closed = 0;     /* テスト中に ML メニューが閉じられた */

static struct stats stats[NUM_ENC];
static int best_enc;
static int bad_glyphs;
static int dump_result;     /* 1 = OK, それ以外 = 失敗 */

static uint32_t char_code(int i)
{
    return ((const uint32_t *) BFNT_CHAR_CODES)[i];
}

static uint32_t char_offset(int i)
{
    return ((const uint32_t *) BFNT_BITMAP_OFFSET)[i];
}

/* 表の値が範囲外や不自然なら 0 を返し、その文字は読まない・描かない */
static int get_glyph(int i, struct glyph *g)
{
    if (i < 0 || i >= NUM_CHARS)
        return 0;

    uint32_t room = ROM0_END - BFNT_BITMAP_DATA;
    uint32_t off = char_offset(i);
    if ((off & 1) || off >= room - GLYPH_HEADER)
        return 0;

    const uint16_t *hdr = (const uint16_t *)(BFNT_BITMAP_DATA + off);
    g->w   = hdr[0];
    g->h   = hdr[1];
    g->adv = hdr[2];
    g->xo  = hdr[3];
    g->yo  = hdr[4];
    g->bits = (const uint8_t *)(hdr + 5);

    if (g->w > MAX_GLYPH_W || g->xo > MAX_GLYPH_W || g->w + g->xo > MAX_GLYPH_W)
        return 0;
    if (g->h > MAX_GLYPH_H || g->yo > MAX_GLYPH_H || g->h + g->yo > MAX_GLYPH_H)
        return 0;
    if (g->adv > MAX_GLYPH_W)
        return 0;

    uint32_t size = (g->w + 7) / 8 * g->h;
    return off + GLYPH_HEADER + size <= room;
}

static void draw_glyph(const struct glyph *g, int x, int y, int color)
{
    uint8_t * const bvram = bmp_vram();
    if (!bvram)
        return;

    int stride = (g->w + 7) / 8;
    for (int i = 0; i < g->h; i++)
    {
        for (int j = 0; j < g->w; j++)
        {
            int px = x + g->xo + j;
            int py = y + g->yo + i;
            if (px < 0 || px >= 720 || py < 0 || py >= 480)
                continue;
            if (g->bits[i * stride + j / 8] & (0x80 >> (j % 8)))
                bmp_putpixel_fast(bvram, px, py, color);
        }
    }
}

/* UTF-8 のバイト列を詰めた値 (先頭バイトが上位) を Unicode にする。違えば -1 */
static int unpack_utf8(uint32_t c)
{
    if (c < 0x80)
        return c;
    if (c >= 0xC280 && c <= 0xDFBF && (c & 0xC0) == 0x80)
        return ((c >> 8) & 0x1F) << 6 | (c & 0x3F);
    if (c >= 0xE0A080 && c <= 0xEFBFBF && (c & 0xC0C0) == 0x8080)
        return ((c >> 16) & 0x0F) << 12 | ((c >> 8) & 0x3F) << 6 | (c & 0x3F);
    return -1;
}

static int to_unicode(uint32_t c, int enc)
{
    switch (enc)
    {
        case ENC_UTF8_BE:
            return unpack_utf8(c);
        case ENC_UTF8_LE:
            if (c < 0x80)
                return c;
            if (c < 0x10000)
                return unpack_utf8((c & 0xFF) << 8 | c >> 8);
            if (c < 0x1000000)
                return unpack_utf8((c & 0xFF) << 16 | (c & 0xFF00) | c >> 16);
            return -1;
        default:
            return c < 0x10000 ? (int) c : -1;
    }
}

static int is_hiragana(int u) { return u >= 0x3041 && u <= 0x309F; }
static int is_katakana(int u) { return (u >= 0x30A0 && u <= 0x30FF) || (u >= 0xFF66 && u <= 0xFF9F); }
static int is_kanji(int u)
{
    return (u >= 0x3400 && u <= 0x4DBF) || (u >= 0x4E00 && u <= 0x9FFF) || (u >= 0xF900 && u <= 0xFAFF);
}

static void count_chars()
{
    memset(stats, 0, sizeof(stats));
    bad_glyphs = 0;

    for (int i = 0; i < NUM_CHARS && !quit; i++)
    {
        uint32_t c = char_code(i);
        for (int e = 0; e < NUM_ENC; e++)
        {
            int u = to_unicode(c, e);
            if (u >= 0x20 && u < 0x7F)  stats[e].ascii++;
            else if (is_hiragana(u))    stats[e].hira++;
            else if (is_katakana(u))    stats[e].kata++;
            else if (is_kanji(u))       stats[e].kanji++;
            else                        stats[e].other++;
        }

        struct glyph g;
        if (!get_glyph(i, &g))
            bad_glyphs++;
    }

    /* かなが一番多く見つかる読み方を採用。同数なら漢字の数で決める */
    best_enc = 0;
    for (int e = 1; e < NUM_ENC; e++)
    {
        int kana  = stats[e].hira + stats[e].kata;
        int kana0 = stats[best_enc].hira + stats[best_enc].kata;
        if (kana > kana0 || (kana == kana0 && stats[e].kanji > stats[best_enc].kanji))
            best_enc = e;
    }
}

static int find_unicode(int u)
{
    for (int i = 0; i < NUM_CHARS; i++)
        if (to_unicode(char_code(i), best_enc) == u)
            return i;
    return -1;
}

static int put_utf8(char *p, int u)
{
    if (u < 0x20 || u == 0x7F || u > 0xFFFF || (u >= 0xD800 && u <= 0xDFFF))
        return 0;
    if (u < 0x80)
    {
        p[0] = u;
        return 1;
    }
    if (u < 0x800)
    {
        p[0] = 0xC0 | u >> 6;
        p[1] = 0x80 | (u & 0x3F);
        return 2;
    }
    p[0] = 0xE0 | u >> 12;
    p[1] = 0x80 | ((u >> 6) & 0x3F);
    p[2] = 0x80 | (u & 0x3F);
    return 3;
}

/* 全文字の一覧をメモリ上に作り、まとめて1回で書く */
static int dump_to_card()
{
    const int line_max = 100;
    int size = (NUM_CHARS + 20) * line_max;
    char *buf = fio_malloc(size);
    if (!buf)
        return 0;

    int len = 0;
    len += snprintf(buf + len, line_max, "# 5D2.212 BFNT\n");
    len += snprintf(buf + len, line_max, "# codes=%08x offsets=%08x data=%08x\n",
                    BFNT_CHAR_CODES, BFNT_BITMAP_OFFSET, BFNT_BITMAP_DATA);
    len += snprintf(buf + len, line_max, "# chars=%d bad=%d\n", NUM_CHARS, bad_glyphs);
    for (int e = 0; e < NUM_ENC; e++)
    {
        len += snprintf(buf + len, line_max, "# %s%s:", e == best_enc ? "*" : "", enc_names[e]);
        len += snprintf(buf + len, line_max, " ascii=%d hira=%d kata=%d kanji=%d other=%d\n",
                        stats[e].ascii, stats[e].hira, stats[e].kata, stats[e].kanji, stats[e].other);
    }
    len += snprintf(buf + len, line_max, "# index code offset w h adv xo yo char\n");

    for (int i = 0; i < NUM_CHARS && !quit; i++)
    {
        struct glyph g;
        uint32_t c = char_code(i);
        len += snprintf(buf + len, line_max, "%d %08x %08x ", i, c, char_offset(i));
        if (get_glyph(i, &g))
            len += snprintf(buf + len, line_max, "%d %d %d %d %d ", g.w, g.h, g.adv, g.xo, g.yo);
        else
            len += snprintf(buf + len, line_max, "BAD ");
        len += put_utf8(buf + len, to_unicode(c, best_enc));
        buf[len++] = '\n';
    }

    int ok = 0;
    FILE *f = quit ? NULL : FIO_CreateFile(DUMP_FILE);
    if (f)
    {
        ok = FIO_WriteFile(f, buf, len) == len;
        FIO_CloseFile(f);
    }
    fio_free(buf);
    return ok;
}

static void draw_footer()
{
    bmp_printf(FONT_SMALL, 4, 464,
               "Page %d/%d   Wheel or left/right: page   INFO: redraw   MENU/SET: exit",
               page + 1, NUM_PAGES);
}

static void draw_summary()
{
    int y = 10;
    bmp_printf(FONT_LARGE, 10, y, "Canon font test (5D2 2.1.2)");
    y += 45;
    bmp_printf(FONT_MED, 10, y, "Characters: %d   Bad entries: %d", NUM_CHARS, bad_glyphs);
    y += 35;

    for (int e = 0; e < NUM_ENC; e++)
    {
        int fnt = e == best_enc ? FONT(FONT_MED, COLOR_YELLOW, COLOR_BLACK) : FONT_MED;
        bmp_printf(fnt, 10, y, "%s%s", enc_names[e], e == best_enc ? "  <- best match" : "");
        y += 26;
        bmp_printf(fnt, 40, y, "Hiragana %d  Katakana %d  Kanji %d",
                   stats[e].hira, stats[e].kata, stats[e].kanji);
        y += 26;
        bmp_printf(fnt, 40, y, "ASCII %d  Other %d", stats[e].ascii, stats[e].other);
        y += 36;
    }

    if (dump_result == 1)
        bmp_printf(FONT(FONT_MED, COLOR_GREEN1, COLOR_BLACK), 10, y, "Saved: %s", DUMP_FILE);
    else
        bmp_printf(FONT(FONT_MED, COLOR_RED, COLOR_BLACK), 10, y, "Could not save %s", DUMP_FILE);
}

static const uint16_t samples[][8] = {
    { 0x65E5, 0x672C, 0x8A9E },                         /* 日本語 */
    { 0x3072, 0x3089, 0x304C, 0x306A },                 /* ひらがな */
    { 0x30AB, 0x30BF, 0x30AB, 0x30CA },                 /* カタカナ */
    { 0x64AE, 0x5F71 },                                 /* 撮影 */
    { 0x518D, 0x751F },                                 /* 再生 */
    { 0x8A2D, 0x5B9A },                                 /* 設定 */
    { 0x9732, 0x51FA },                                 /* 露出 */
    { 0x7D5E, 0x308A },                                 /* 絞り */
    { 0x611F, 0x5EA6 },                                 /* 感度 */
    { 0x52D5, 0x753B },                                 /* 動画 */
    { 0x30B7, 0x30E3, 0x30C3, 0x30BF, 0x30FC },         /* シャッター */
    { 0x30E1, 0x30CB, 0x30E5, 0x30FC },                 /* メニュー */
    { 0x4FDD, 0x5B58 },                                 /* 保存 */
    { 0x521D, 0x671F, 0x5316 },                         /* 初期化 */
};

static void draw_samples()
{
    int found = 0, total = 0;

    for (int s = 0; s < COUNT(samples); s++)
    {
        int x = 10 + (s % 2) * 355;
        int y = 50 + (s / 2) * 57;
        bmp_printf(FONT_SMALL, x, y + 14, "%2d", s + 1);
        x += 30;

        for (int k = 0; k < COUNT(samples[s]) && samples[s][k]; k++)
        {
            struct glyph g;
            total++;
            if (get_glyph(find_unicode(samples[s][k]), &g))
            {
                draw_glyph(&g, x, y, COLOR_WHITE);
                x += MAX(g.adv, 16);
                found++;
            }
            else
            {
                /* 見つからない字: 赤い枠と文字コード */
                bmp_draw_rect(COLOR_RED, x, y, 40, 40);
                bmp_printf(FONT(FONT_SMALL, COLOR_RED, COLOR_BLACK), x + 4, y + 14, "%04x", samples[s][k]);
                x += 46;
            }
        }
    }
    bmp_printf(FONT_MED, 10, 10, "Samples: found %d of %d (red box = missing)", found, total);
}

static void draw_chars(int first)
{
    int last = MIN(first + PER_PAGE, NUM_CHARS);
    bmp_printf(FONT_SMALL, 4, 4, "Characters %d-%d of %d", first, last - 1, NUM_CHARS);

    for (int i = first; i < last && gui_menu_shown(); i++)
    {
        int x = ((i - first) % COLS) * CELL_W;
        int y = ((i - first) / COLS) * CELL_H + GRID_Y;
        struct glyph g;
        int ok = get_glyph(i, &g);
        bmp_printf(FONT(FONT_SMALL, ok ? COLOR_CYAN : COLOR_RED, COLOR_BLACK), x + 2, y, "%x", char_code(i));
        if (ok)
            draw_glyph(&g, x + 2, y + 13, COLOR_WHITE);
    }
}

static void draw_page(int p)
{
    bmp_fill(COLOR_BLACK, 0, 0, 720, 480);
    if (p == 0)
        draw_summary();
    else if (p == 1)
        draw_samples();
    else
        draw_chars((p - FIRST_CHAR_PAGE) * PER_PAGE);
    draw_footer();
}

static void bfnt_test_task()
{
    /* 進行中のメニュー描画が終わるのを待つ */
    msleep(300);
    bmp_fill(COLOR_BLACK, 0, 0, 720, 480);
    bmp_printf(FONT_LARGE, 10, 10, "Reading Canon font...");

    count_chars();
    dump_result = dump_to_card();

    TASK_LOOP
    {
        if (quit || !gui_menu_shown())
            break;
        if (dirty)
        {
            dirty = 0;
            draw_page(page);
        }
        msleep(50);
    }

    menu_redraw_blocked = 0;
    running = 0;
    if (gui_menu_shown())
        menu_redraw();
    else if (!ml_shutdown_requested)
        redraw();   /* 閉じたあとに描いた分が残らないように */
}

static MENU_SELECT_FUNC(bfnt_test_start)
{
    if (running)
        return;
    page = 0;
    quit = 0;
    dirty = 1;
    closed = 0;
    running = 1;
    menu_redraw_blocked = 1;

    /* 奇数が返ったら失敗 (modules/lua/lua_task.c と同じ見分け方) */
    uint32_t id = task_create("bfnt_test", 0x1c, 0x4000, bfnt_test_task, 0);
    if (id & 1)
    {
        menu_redraw_blocked = 0;
        running = 0;
    }
}

/* GUI タスクから呼ばれる。0 を返すと、そのボタンは ML メニューにも Canon にも渡らない */
int handle_bfnt_test_keys(struct event * event)
{
    if (!running)
        return 1;

    /* 集計や書き出しの途中でメニューが閉じたら、終わるのを待たずにボタンを返す */
    if (!gui_menu_shown())
    {
        closed = 1;
        quit = 1;
        menu_redraw_blocked = 0;
    }
    if (closed)
        return 1;

    switch (event->param)
    {
        case BGMT_WHEEL_UP:
        case BGMT_WHEEL_LEFT:
        case BGMT_PRESS_LEFT:
        case BGMT_PRESS_UP:
            page = MOD(page - 1, NUM_PAGES);
            dirty = 1;
            return 0;

        case BGMT_WHEEL_DOWN:
        case BGMT_WHEEL_RIGHT:
        case BGMT_PRESS_RIGHT:
        case BGMT_PRESS_DOWN:
            page = MOD(page + 1, NUM_PAGES);
            dirty = 1;
            return 0;

        case BGMT_INFO:
            dirty = 1;
            return 0;

        case BGMT_MENU:
        case BGMT_PRESS_SET:
        case BGMT_TRASH:
            quit = 1;
            return 0;

        /* 半押しは終了したうえで、そのまま ML メニューを閉じる処理に渡す */
        case BGMT_PRESS_HALFSHUTTER:
            quit = 1;
            return 1;

        /* テスト中に押しても何も起きないようにするボタン */
        case BGMT_PLAY:
        case BGMT_LV:
        case BGMT_PICSTYLE:
        case BGMT_JOY_CENTER:
        case BGMT_PRESS_ZOOM_IN:
        case BGMT_PRESS_ZOOM_OUT:
        case BGMT_PRESS_UP_LEFT:
        case BGMT_PRESS_UP_RIGHT:
        case BGMT_PRESS_DOWN_LEFT:
        case BGMT_PRESS_DOWN_RIGHT:
            return 0;
    }
    return 1;
}

static struct menu_entry bfnt_test_menu[] = {
    {
        .name   = "Canon font test",
        .select = bfnt_test_start,
        .icon_type = IT_ACTION,
        .help   = "Show the characters in Canon's built-in font (read only).",
        .help2  = "Also saves the list to " DUMP_FILE,
    },
};

static void bfnt_test_init()
{
    menu_add("Debug", bfnt_test_menu, COUNT(bfnt_test_menu));
}

INIT_FUNC("bfnt_test", bfnt_test_init);
