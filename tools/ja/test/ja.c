/* 日本語の描画・読み込み・テスト画面を、壊れたデータも含めて確かめる */
#include "host.h"
#include "ja_font.h"

/* ja_test.c に要る ML の部品 */
#define IT_ACTION 0
#define MENU_SELECT_FUNC(f) void f(void *priv, int delta)
#define INIT_FUNC(n, f) void init_(void) { f(); }
struct menu_entry { const char *name; void (*select)(void *, int); int icon_type; const char *help, *help2; };
struct event { int param; };
#include "bgmt_defs.h"
static int free_malloc = 700 * 1024, free_shared = 3000 * 1024, max_region = 2000 * 1024, region_err;
static int loaded_bytes();
int GetFreeMemForMalloc() { return free_malloc - loaded_bytes(); }
int GetFreeMemForAllocateMemory() { return free_shared; }
int GetSizeOfMaxRegion(int *r) { *r = max_region; return region_err; }
static int menu = 1, menu_redrawn, canon_redrawn, ml_shutdown_requested, task_fail, clock_ms;
int menu_redraw_blocked;
static int gui_menu_shown() { return menu; }
static void menu_redraw() { menu_redrawn++; }
static void redraw() { canon_redrawn++; }
static void menu_add(const char *tab, struct menu_entry *e, int n) { assert(!strcmp(tab, "Debug") && n == 1); }
static int get_ms_clock() { return clock_ms += 7; }
static void (*task)();
static uint32_t task_create(const char *n, int prio, int stack, void (*f)(), int a) { task = f; return task_fail ? 9 : 0x246; }
#define TASK_LOOP for (int k = 0; k < 100 && !ml_shutdown_requested; k++)
static void tick();
static void msleep(int ms) { tick(); }
#include "ja_test.c"

#define F23 ((font *) font_dynamic[2].bitmap)
#define F32 ((font *) font_dynamic[4].bitmap)
static int loaded_bytes()
{
    int n, a, b;
    ja_font_info(FONT_MED, &n, &a), ja_font_info(FONT_LARGE, &n, &b);
    return a + b;
}
static char dir_[200];
int ja_find_test(font *f, int ch);     /* run.py が rbf_font.c に足す */

static int next_is(const char *s, int want, int bytes)
{
    const char *p = s;
    int got = utf8_next(&p);
    if (got != want || p - s != bytes) printf("utf8 %02x..: %x %d\n", (uint8_t) s[0], got, (int) (p - s));
    return got == want && p - s == bytes;
}

static void test_utf8()
{
    for (int c = 1; c < 256; c++)       /* 1バイトだけの文字列 */
    {
        char s[2] = { c, 0 };
        assert(next_is(s, c >= 0xC2 && c <= 0xF4 ? JA_BAD_CHAR : c, 1));
    }
    assert(next_is("日", JA_CHAR | 0x65E5, 3) && next_is("°", JA_CHAR | 0xB0, 2));
    assert(next_is("\xC2\x80", JA_CHAR | 0x80, 2) && next_is("\xDF\xBF", JA_CHAR | 0x7FF, 2));
    assert(next_is("\xE0\xA0\x80", JA_CHAR | 0x800, 3) && next_is("\xEF\xBF\xBF", JA_CHAR | 0xFFFF, 3));
    assert(next_is("\xE0\x9F\xBF", JA_BAD_CHAR, 3));            /* 長すぎる書き方 */
    assert(next_is("\xED\xA0\x80", JA_BAD_CHAR, 3));            /* サロゲート */
    assert(next_is("\xF0\x9F\x98\x80", JA_BAD_CHAR, 4));        /* U+FFFF より上 */
    assert(next_is("\xE6\x97", JA_BAD_CHAR, 2) && next_is("\xE6\x97" "A", JA_BAD_CHAR, 2));
    assert(next_is("\xE6" "A", JA_BAD_CHAR, 1) && next_is("\xE6\xE6\x97\xA5", JA_BAD_CHAR, 1));
    assert(next_is("\xE6\n", JA_BAD_CHAR, 1) && next_is(SYM_ISO "100", 0x80, 1) && next_is("\xC1\x81", 0xC1, 1));
}

static char *guarded(const char *s, int n)      /* 終端の直後が触れないページになる文字列 */
{
    int pad = -(n + 1) & 7;
    char *p = (char *) guard_malloc(n + 1 + pad) + pad;
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}
static void release(char *p, int n) { guard_free(p - (-(n + 1) & 7)); }

static void test_drawing()
{
    assert(!ja_font_load(FONT_MED) && !ja_font_load(FONT_LARGE) && !ja_font_load(FONT_MED));
    assert(live_blocks > 2);
    int a = rbf_str_width(F23, "ISO ");
    assert(rbf_str_width(F23, "日本語") == 66 && rbf_str_width(F32, "日本語") == 90);
    assert(rbf_str_width(F23, "ISO 日本語\n日") == a + 66);
    assert(rbf_str_width(F23, "鑿") == 23 && rbf_str_width(F23, "\xE6\x97") == 23);
    /* 幅で切っても、字の途中にならない */
    for (int w = 0; w < 200; w++)
        assert(rbf_strlen_clipped(F23, "日本語日本語", w) == MIN(w / 22, 6) * 3 &&
               rbf_str_clipped_width(F23, "日本語日本語", w) == MIN(w / 22, 6) * 22);

    /* でたらめなバイト列。どの切り方・そろえ方でも、範囲の外を読まず、画面の外に書かない */
    uint32_t seed = 7;
    #define RND(n) ((int) ((seed = seed * 1103515245 + 12345) >> 8) % (n))
    static const char *parts[] = { "日", "本", "鑿", "A", " ", "*", "\n", SYM_ISO, SYM_WARNING, "\xE6", "\x97", "\xF0\x9F", "\xC2", "ー" };
    for (int n = 0; n < 60000; n++)
    {
        char s[64];
        int len = 0, max = RND(18);
        while (len < max)
        {
            if (RND(3)) { const char *p = parts[RND(COUNT(parts))]; strcpy(s + len, p); len += strlen(p); }
            else s[len++] = 1 + RND(255);
        }
        char *g = guarded(s, len);
        int id = RND(8);
        font *f = (font *) font_dynamic[id].bitmap;
        uint32_t spec = FONT_DYN(id, RND(256), RND(8) ? RND(256) : NO_BG_ERASE) | RND(4) << 24
                      | (RND(3) ? 0 : SHADOW_MASK) | (RND(2) ? FONT_ALIGN_FILL : 0) | (RND(2) ? FONT_TEXT_WIDTH((uint32_t) RND(400)) : 0);
        int w = rbf_str_width(f, g), c = rbf_str_clipped_width(f, g, RND(300)), k = rbf_strlen_clipped(f, g, RND(300));
        assert(w >= 0 && c < 300 && k <= len);
        /* 英字は元から画面の右下を越えられる (変更していない)。越えない位置で試す */
        int lines = 1;
        for (int i = 0; i < len; i++) lines += s[i] == '\n';
        int x = RND(100), y = RND(480);
        rbf_draw_string(f, x, MIN(y, MAX(0, BMP_H_PLUS - lines * 40)), g, spec);
        assert(!memcmp(g, s, len) && !g[len]);
        release(g, len);
    }
    assert(outside == 0);
    /* 画面の四すみをまたぐ位置 */
    for (int x = -200; x < 1000; x += 7)
        for (int y = -100; y < 600; y += 11)
            for (int sh = 0; sh < 2; sh++)
                rbf_draw_string(F32, x, y, "日", FONT(FONT_LARGE, 1, 2) | (sh ? SHADOW_MASK : 0)),
                rbf_draw_string(F32, x, y, "鑿", FONT(FONT_LARGE, 1, 2) | (sh ? SHADOW_MASK : 0));
    assert(outside == 0);
    ja_font_unload(FONT_MED), ja_font_unload(FONT_LARGE), ja_font_unload(FONT_LARGE);
    assert(rbf_str_width(F23, "日本語") == 69);         /* フォントが無ければ印の幅 */
}

/* 読み込みの失敗。どれでも理由が返り、メモリもファイルも残らず、日本語は印になる */
static void expect_error(const char *want)
{
    int blocks = live_blocks;
    const char *e = ja_font_load(FONT_MED);
    if (!e || strcmp(e, want)) { printf("expected '%s', got '%s'\n", want, e ? e : "OK"); abort(); }
    assert(live_blocks == blocks && open_files == 0 && !F23->ja);
    bmp_printf(FONT_MED, 0, 0, "日本語 ABC");
}

static void write_file(const uint8_t *d, int n)
{
    FILE *f = fopen("ML/FONTS/MPLUS23.MJF", "wb");
    fwrite(d, 1, n, f);
    fclose(f);
}

static uint32_t crc(const uint8_t *d, int n)
{
    uint32_t c = ~0u;
    for (int i = 0; i < n; i++)
    {
        if (i >= 12 && i < 16) continue;
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0);
    }
    return ~c;
}

static void test_loading()
{
    static uint8_t d[500000], b[500000];
    FILE *f = fopen("ML/FONTS/MPLUS23.MJF", "rb");
    int n = fread(d, 1, sizeof(d), f), count = d[8] | d[9] << 8;
    fclose(f);

    remove("ML/FONTS/MPLUS23.MJF"); expect_error("file not found");
    write_file(d, 0);       expect_error("bad file size");
    write_file(d, 16);      expect_error("bad file size");
    write_file(d, 17);      expect_error("file is damaged");
    write_file(d, n - 1);   expect_error("file is damaged");
    write_file(d, n / 2);   expect_error("file is damaged");
    memset(b, 0, sizeof(b)); memcpy(b, d, n);
    write_file(b, n + 1);   expect_error("file is damaged");
    write_file(b, 500000);  expect_error("bad file size");
    /* どこか1ビットだけ違う */
    for (int i = 0; i < n; i += i < 64 ? 1 : 997)
    {
        memcpy(b, d, n); b[i] ^= 1 << (i % 8);
        write_file(b, n); expect_error("file is damaged");
    }
    /* CRC は正しいが中身がおかしい */
    #define BAD(...) do { memcpy(b, d, n); __VA_ARGS__; uint32_t c = crc(b, n); memcpy(b + 12, &c, 4); write_file(b, n); expect_error("file is damaged"); } while (0)
    BAD(b[4] = 2); BAD(b[5] = 24); BAD(b[6] = 4); BAD(b[8]++); BAD(b[8]--); BAD(b[8] = b[9] = 0); BAD(b[9] = 0xFF);
    BAD(memcpy(b + 18, b + 16, 2)); BAD(b[16] = b[17] = 0xFF);
    BAD(b[16 + 2 * count] = 0); BAD(b[16 + 3 * count - 1] = 25);

    write_file(d, n);
    fail_malloc = 1; expect_error("not enough memory");
    fail_malloc = 2; expect_error("read error");
    short_read = 1; expect_error("read error");
    short_read = 3; expect_error("read error");
    free_malloc = 100 * 1024; free_shared = 1000 * 1024; expect_error("not enough memory");
    free_shared = 3000 * 1024; max_region = 40 * 1024; expect_error("not enough memory");
    max_region = 2000 * 1024; region_err = 1; expect_error("not enough memory");
    region_err = 0; assert(!ja_font_load(FONT_MED)); ja_font_unload(FONT_MED);
    free_malloc = 700 * 1024; free_shared = 0; assert(!ja_font_load(FONT_MED)); ja_font_unload(FONT_MED);
    free_shared = 3000 * 1024;
    assert(!strcmp(ja_font_load(FONT_CANON), "no base font"));
    assert(open_files == 0);
}

/* テスト画面 */
static int act, ticks;
static int key(int p) { struct event e = { p }; return handle_ja_test_keys(&e); }
static void tick()
{
    ticks++;
    if (ticks < 4) return;
    if (act == 0) assert(!key(BGMT_MENU));
    if (act == 1) assert(!key(BGMT_PRESS_SET));
    if (act == 2) assert(!key(BGMT_TRASH));
    if (act == 3) assert(key(BGMT_PRESS_HALFSHUTTER) == 1);
    if (act == 4) menu = 0;
    if (act == 5) ml_shutdown_requested = 1;
    if (act == 6) { if (ticks == 4) { dirty = 0; assert(!key(BGMT_INFO) && dirty); assert(!key(BGMT_WHEEL_UP) && !key(BGMT_PLAY) && !key(BGMT_PRESS_LEFT)); } if (ticks == 8) key(BGMT_MENU); }
}

static void save_screen(const char *name)
{
    char path[300];
    snprintf(path, sizeof(path), "%s/%s", dir_, name);
    FILE *f = fopen(path, "wb");
    for (int y = 0; y < 480; y++) fwrite(bmp_vram() + y * BMPPITCH, 1, 720, f);
    fclose(f);
}

static void run_screen(int a, const char *name)
{
    int blocks = live_blocks;
    act = a; ticks = 0; menu = 1; ml_shutdown_requested = 0; free_malloc = 700 * 1024;
    memset(screen, 0, sizeof(screen));
    ja_test_start(0, 0);
    assert(running && menu_redraw_blocked && !key(BGMT_WHEEL_DOWN));
    ja_test_start(0, 0);
    task();
    assert(!running && !menu_redraw_blocked && key(BGMT_MENU) == 1);
    assert(live_blocks == blocks && open_files == 0 && !F23->ja && !F32->ja && outside == 0);
    if (name) save_screen(name);
}

int main(int argc, char **argv)
{
    snprintf(dir_, sizeof(dir_), "%s", argv[1]);
    _load_fonts();
    test_utf8();
    test_drawing();
    test_loading();

    init_();
    for (int a = 0; a < 7; a++) run_screen(a, a ? 0 : "ok.raw");
    assert(menu_redrawn == 6 && canon_redrawn == 1);
    /* 見本の字がすべてフォントにある (印になるのは最後の行の2つだけ) */
    ja_font_load(FONT_MED), ja_font_load(FONT_LARGE);
    int boxes = 0;
    #undef bmp_printf
    #define bmp_printf(f, x, y, s) do { const char *p = s; while (*p) { int c = utf8_next(&p); boxes += c >= JA_CHAR && ja_find_test((font *) fontspec_font(f)->bitmap, c) < 0; } } while (0)
    #include "samples.h"
    assert(boxes == 2);
    ja_font_unload(FONT_MED), ja_font_unload(FONT_LARGE);

    /* 読み込みの途中でメニューが閉じられた: すぐボタンを返し、開き直しても止まらない */
    act = 9; menu = 1; ja_test_start(0, 0); menu = 0;
    assert(key(BGMT_MENU) == 1 && !menu_redraw_blocked && quit);
    menu = 1; assert(key(BGMT_MENU) == 1);
    task(); assert(!running && !F23->ja);
    /* タスクが作れない */
    task_fail = 1; ja_test_start(0, 0); assert(!running && !menu_redraw_blocked && key(BGMT_MENU) == 1); task_fail = 0;
    /* フォントのファイルが無くても画面は出る */
    rename("ML/FONTS/MPLUS23.MJF", "ML/FONTS/x"); rename("ML/FONTS/MPLUS32.MJF", "ML/FONTS/y");
    run_screen(0, "nofont.raw");
    rename("ML/FONTS/x", "ML/FONTS/MPLUS23.MJF"); rename("ML/FONTS/y", "ML/FONTS/MPLUS32.MJF");
    puts("ja: OK");
}
