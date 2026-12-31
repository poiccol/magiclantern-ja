/** \file
 * 自前のフォントで日本語を表示するテスト。
 *
 * Debug メニューの "Japanese test" を選んだときだけ、カードから日本語フォントを読み、
 * 見本と使ったメモリを画面に出す。閉じるとメモリを返す。
 * カードにもカメラの設定 (プロパティ) にも書き込まない。
 *
 * 画面とボタンの扱いは bfnt_test.c と同じ。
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
#include "timer.h"
#include "ja_font.h"
#include "ja_lang.h"
#include "ja_test.h"

extern int menu_redraw_blocked;
extern int GetFreeMemForMalloc();
extern int GetFreeMemForAllocateMemory();

static volatile int running = 0;
static volatile int quit = 0;
static volatile int dirty = 0;
static volatile int closed = 0;     /* テスト中に ML メニューが閉じられた */

static const int fonts[2] = { FONT_MED, FONT_LARGE };      /* 23px, 32px */
static const char *errors[2];
static int already_loaded[2];
static int free_before[2], free_after[2];       /* malloc, AllocateMemory */
static int load_ms;

static void get_free_memory(int free[2])
{
    free[0] = GetFreeMemForMalloc();
    free[1] = GetFreeMemForAllocateMemory();
}

/* 見本に使う字は、対訳表にあるものだけにする (「無い字」の行を除く) */
static void draw_samples()
{
    bmp_printf(FONT(FONT_LARGE, COLOR_YELLOW, COLOR_BLACK), 10, 6, "日本語  Japanese test");
    bmp_printf(FONT_LARGE, 10, 42, "インターバル撮影  シャッター/絞り");
    bmp_printf(FONT_LARGE, 10, 78, "露出の直接制御: ON  ISO感度 1600");

    bmp_printf(FONT_MED, 10, 122, "ミラーが上がってからシャッターが開くまでの時間");
    bmp_printf(FONT_MED, 10, 149, "ISO の調整。マイナスにすると明るい部分の階調がなめらかになる");
    bmp_printf(FONT_MED, 10, 176, "警告: 録画が止まることがある！（動画モード、30分）");
    bmp_printf(FONT_MED, 10, 203, "記号  " SYM_ISO "1600  " SYM_F_SLASH "2.8  " SYM_1_SLASH "250  "
               "23" SYM_DEGREE "C  " SYM_PLUSMINUS "1EV  5" SYM_MICRO "s  " SYM_WARNING);
    /* 字が無いときと、UTF-8 が途中で切れたときの印 */
    bmp_printf(FONT_MED, 10, 230, "No glyph: 鑿   Broken text: \xE6\x97");
}

static void draw_page()
{
    bmp_fill(COLOR_BLACK, 0, 0, 720, 480);

    int t0 = get_ms_clock();
    draw_samples();
    int draw_ms = get_ms_clock() - t0;

    int y = 266;
    int font_total = 0;
    for (int i = 0; i < 2; i++, y += 24)
    {
        int px = fontspec_height(fonts[i]);
        int chars, bytes;
        ja_font_info(fonts[i], &chars, &bytes);
        font_total += bytes;
        if (errors[i])
            bmp_printf(FONT(FONT_MED, COLOR_RED, COLOR_BLACK), 10, y, "%dpx font: %s", px, errors[i]);
        else
            bmp_printf(FONT(FONT_MED, COLOR_GREEN1, COLOR_BLACK), 10, y,
                       "%dpx font: %d chars, %d bytes%s", px, chars, bytes, already_loaded[i] ? " (shared)" : "");
    }

    int d_entries = 0, d_bytes = 0;
    const char *d_err = 0;
    ja_lang_info(&d_entries, &d_bytes, &d_err);
    if (d_err)
        bmp_printf(FONT(FONT_MED, COLOR_RED, COLOR_BLACK), 10, y, "Dict: %s", d_err);
    else if (d_entries)
        bmp_printf(FONT(FONT_MED, COLOR_GREEN1, COLOR_BLACK), 10, y, "Dict: %d entries, %d bytes", d_entries, d_bytes);
    else
        bmp_printf(FONT(FONT_MED, COLOR_GRAY(50), COLOR_BLACK), 10, y, "Dict: not loaded");
    y += 28;

    bmp_printf(FONT_MED, 10, y, "Free before: %dK + %dK", free_before[0] / 1024, free_before[1] / 1024);
    y += 24;
    bmp_printf(FONT_MED, 10, y, "Free now: %dK + %dK", free_after[0] / 1024, free_after[1] / 1024);
    y += 24;
    bmp_printf(FONT_MED, 10, y, "Resident (fonts+dict): %d bytes", font_total + d_bytes);
    y += 24;
    bmp_printf(FONT_MED, 10, y, "Load: %d ms   Draw: %d ms", load_ms, draw_ms);

    bmp_printf(FONT_SMALL, 4, 464, "MENU / SET / trash: exit   INFO: redraw");
}

static void ja_test_task()
{
    /* 進行中のメニュー描画が終わるのを待つ */
    msleep(300);
    bmp_fill(COLOR_BLACK, 0, 0, 720, 480);
    bmp_printf(FONT_LARGE, 10, 10, "Loading Japanese font...");

    get_free_memory(free_before);
    int t0 = get_ms_clock();
    for (int i = 0; i < 2; i++)
    {
        int chars = 0, bytes = 0;
        ja_font_info(fonts[i], &chars, &bytes);
        already_loaded[i] = chars > 0;
        errors[i] = already_loaded[i] ? 0 : ja_font_load(fonts[i]);
    }
    load_ms = get_ms_clock() - t0;
    get_free_memory(free_after);

    TASK_LOOP
    {
        if (quit || !gui_menu_shown())
            break;
        if (dirty)
        {
            dirty = 0;
            draw_page();
        }
        msleep(50);
    }

    /* 常駐フォントを共有している場合は解放せず、このテストで新たに読んだ分だけ返す */
    for (int i = 0; i < 2; i++)
    {
        if (!already_loaded[i])
            ja_font_unload(fonts[i]);
    }

    menu_redraw_blocked = 0;
    running = 0;
    if (gui_menu_shown())
        menu_redraw();
    else if (!ml_shutdown_requested)
        redraw();   /* 閉じたあとに描いた分が残らないように */
}

static MENU_SELECT_FUNC(ja_test_start)
{
    if (running)
        return;
    quit = 0;
    dirty = 1;
    closed = 0;
    running = 1;
    menu_redraw_blocked = 1;

    /* 奇数が返ったら失敗 (modules/lua/lua_task.c と同じ見分け方) */
    uint32_t id = task_create("ja_test", 0x1c, 0x4000, ja_test_task, 0);
    if (id & 1)
    {
        menu_redraw_blocked = 0;
        running = 0;
    }
}

/* GUI タスクから呼ばれる。0 を返すと、そのボタンは ML メニューにも Canon にも渡らない */
int handle_ja_test_keys(struct event * event)
{
    if (!running)
        return 1;

    /* 読み込みの途中でメニューが閉じたら、終わるのを待たずにボタンを返す */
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
        case BGMT_WHEEL_UP:
        case BGMT_WHEEL_DOWN:
        case BGMT_WHEEL_LEFT:
        case BGMT_WHEEL_RIGHT:
        case BGMT_PRESS_LEFT:
        case BGMT_PRESS_RIGHT:
        case BGMT_PRESS_UP:
        case BGMT_PRESS_DOWN:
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

static struct menu_entry ja_test_menu[] = {
    {
        .name   = "Japanese test",
        .select = ja_test_start,
        .icon_type = IT_ACTION,
        .help   = "Show sample Japanese text with the fonts from ML/FONTS.",
        .help2  = "Does not write anything to the card or the camera.",
    },
};

static void ja_test_init()
{
    menu_add("Debug", ja_test_menu, COUNT(ja_test_menu));
}

INIT_FUNC("ja_test", ja_test_init);
