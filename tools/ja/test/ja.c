/* 日本語の描画・読み込み・辞書翻訳・テスト画面を、壊れたデータも含めて確かめる */
#include "host.h"
#include "ja_font.h"
#include "ja_lang.h"

/* ja_test.c / ja_lang.c に要る ML の部品 */
#define IT_ACTION 0
#define MENU_WARN_NOT_WORKING 3
#define CHOICES(...) (const char *[]) { __VA_ARGS__ }
#define CONFIG_INT(name, var, val) int var = (val)
#define MENU_SELECT_FUNC(f) void f(void *priv, int delta)
#define MENU_UPDATE_FUNC(f) void f(struct menu_entry *entry, struct menu_display_info *info)
#define MENU_SET_WARNING(level, fmt, ...) do { snprintf(last_warn, sizeof(last_warn), fmt, ## __VA_ARGS__); } while (0)
#define INIT_FUNC(n, f) void init_(void) { f(); }
struct menu_display_info { char *warning; };
struct menu_entry { const char *name; void *priv; int min, max; const char **choices; void (*select)(void *, int); void (*update)(struct menu_entry *, struct menu_display_info *); int icon_type; const char *help, *help2; };
struct event { int param; };
#include "bgmt_defs.h"
static char last_warn[160];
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
static int menu_added_debug, menu_added_prefs;
static void menu_add(const char *tab, struct menu_entry *e, int n)
{
    if (!strcmp(tab, "Debug")) { assert(n == 1); menu_added_debug++; }
    else if (!strcmp(tab, "Prefs")) { assert(n == 1); menu_added_prefs++; }
    else abort();
}
static int get_ms_clock() { return clock_ms += 7; }
static void (*task)();
static uint32_t task_create(const char *n, int prio, int stack, void (*f)(), int a) { task = f; return task_fail ? 9 : 0x246; }
#define TASK_LOOP for (int k = 0; k < 100 && !ml_shutdown_requested; k++)
static void tick();
static void msleep(int ms) { tick(); }
#include "ja_lang.c"
#include "ja_test.c"

#define F23 ((font *) font_dynamic[2].bitmap)
#define F32 ((font *) font_dynamic[4].bitmap)
static int loaded_bytes()
{
    int n, a, b, de, db;
    ja_font_info(FONT_MED, &n, &a), ja_font_info(FONT_LARGE, &n, &b);
    ja_lang_info(&de, &db, 0);
    return a + b + db;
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

static void write_dict(const uint8_t *d, int n)
{
    FILE *f = fopen("ML/LANG/JA.MJL", "wb");
    fwrite(d, 1, n, f);
    fclose(f);
}

static uint32_t dict_crc(const uint8_t *d, int n)
{
    uint32_t c = ~0u;
    for (int i = 0; i < n; i++)
    {
        if (i >= 16 && i < 20) continue;
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0u);
    }
    return ~c;
}

static void expect_dict_error(const char *want)
{
    int blocks = live_blocks;
    const char *e = ja_dict_load();
    if (!e || strcmp(e, want)) { printf("dict expected '%s', got '%s'\n", want, e ? e : "OK"); abort(); }
    assert(live_blocks == blocks && open_files == 0 && !g_dict);
}

static void test_utf8_helpers()
{
    char buf[32];
    /* 空・ASCII・ML 記号 */
    strcpy(buf, ""); ja_utf8_trim(buf); assert(!strcmp(buf, ""));
    strcpy(buf, "ISO 100"); ja_utf8_trim(buf); assert(!strcmp(buf, "ISO 100"));
    strcpy(buf, "100" SYM_ISO); ja_utf8_trim(buf); assert(!strcmp(buf, "100" SYM_ISO));
    strcpy(buf, "日" SYM_ISO); ja_utf8_trim(buf); assert(!strcmp(buf, "日" SYM_ISO));
    strcpy(buf, "°" SYM_ISO); ja_utf8_trim(buf); assert(!strcmp(buf, "°" SYM_ISO));
    /* UTF-8 の途中で切れた末尾を安全に削る */
    strcpy(buf, "A\xE6\x97"); ja_utf8_trim(buf); assert(!strcmp(buf, "A"));
    strcpy(buf, "A\xE6"); ja_utf8_trim(buf); assert(!strcmp(buf, "A"));
    strcpy(buf, "日本語\xE6\x97"); ja_utf8_trim(buf); assert(!strcmp(buf, "日本語"));
    strcpy(buf, "A\xC2"); ja_utf8_trim(buf); assert(!strcmp(buf, "A"));
    strcpy(buf, "A\xF0\x9F\x98"); ja_utf8_trim(buf); assert(!strcmp(buf, "A"));
    /* 完全な UTF-8 はそのまま */
    strcpy(buf, "日本語"); ja_utf8_trim(buf); assert(!strcmp(buf, "日本語"));
    assert(!ja_has_non_ascii(0) && !ja_has_non_ascii("Audio") && !ja_has_non_ascii(SYM_ISO "100"));
    assert(ja_has_non_ascii("音声") && ja_has_non_ascii("RAW 動画"));
}

static int act, ticks;
static void test_dict_and_lang()
{
    static uint8_t d[400000], b[400000];
    FILE *f = fopen("ML/LANG/JA.MJL", "rb");
    assert(f);
    int n = (int)fread(d, 1, sizeof(d), f);
    fclose(f);
    assert(n > 20);
    uint32_t count = d[8] | (d[9] << 8) | (d[10] << 16) | (d[11] << 24);

    /* 破損・サイズ異常・CRC 不正・メタデータ異常 */
    remove("ML/LANG/JA.MJL"); expect_dict_error("dict not found");
    write_dict(d, 0);         expect_dict_error("bad dict size");
    write_dict(d, 20);        expect_dict_error("bad dict size");
    write_dict(d, 21);        expect_dict_error("dict is damaged");
    write_dict(d, n - 1);     expect_dict_error("dict is damaged");
    write_dict(d, n / 2);     expect_dict_error("dict is damaged");
    memset(b, 0, sizeof(b)); memcpy(b, d, n);
    write_dict(b, n + 1);     expect_dict_error("dict is damaged");
    write_dict(b, 350000);    expect_dict_error("bad dict size");

    /* 1ビット反転 */
    for (int i = 0; i < n; i += i < 64 ? 1 : 1993)
    {
        memcpy(b, d, n); b[i] ^= 1 << (i % 8);
        write_dict(b, n); expect_dict_error("dict is damaged");
    }

    /* CRC は正しいが中身が壊れている */
    #define DBAD(...) do { memcpy(b, d, n); __VA_ARGS__; uint32_t c = dict_crc(b, n); memcpy(b + 16, &c, 4); write_dict(b, n); expect_dict_error("dict is damaged"); } while (0)
    DBAD(b[0] = 'X');
    DBAD(b[4] = 2);
    DBAD(b[5] = 1);
    DBAD(b[8] = b[9] = b[10] = b[11] = 0);
    DBAD(b[12] = b[13] = b[14] = b[15] = 0);
    DBAD(memcpy(b + 32, b + 20, 8));                  /* ハッシュ重複 */
    DBAD(b[20] = 0xFF; b[21] = 0xFF; b[22] = 0xFF; b[23] = 0xFF); /* 昇順違反 */
    DBAD(b[28] = 0xFF; b[29] = 0xFF; b[30] = 0xFF; b[31] = 0xFF); /* オフセット範囲外 */
    DBAD(b[n - 1] = 'A');                              /* 末尾 NUL 欠落 */

    /* メモリ不足・読み込み失敗 */
    write_dict(d, n);
    fail_malloc = 1; expect_dict_error("not enough memory");
    fail_malloc = 2; expect_dict_error("dict read error");
    short_read = 1;  expect_dict_error("dict read error");
    short_read = 3;  expect_dict_error("dict read error");
    free_malloc = 100 * 1024; free_shared = 1000 * 1024; expect_dict_error("not enough memory");
    free_shared = 3000 * 1024; max_region = 40 * 1024;   expect_dict_error("not enough memory");
    max_region = 2000 * 1024; region_err = 1;            expect_dict_error("not enough memory");
    region_err = 0; free_malloc = 700 * 1024;

    /* 途中失敗時のロールバック (辞書だけ無い場合、先に読んだフォントも解放される) */
    int blocks = live_blocks;
    remove("ML/LANG/JA.MJL");
    ja_lang_set_enabled(1);
    ja_lang_ensure_loaded();
    assert(!g_loaded && g_error && !strcmp(g_error, "dict not found"));
    assert(live_blocks == blocks && !F23->ja && !F32->ja && !g_dict);
    ja_lang_set_drawing(1);
    assert(!strcmp(T("Audio"), "Audio"));
    ja_lang_set_drawing(0);

    /* 正常読み込み・翻訳・言語切替・描画フラグ */
    write_dict(d, n);
    ja_lang_set_enabled(1);
    ja_lang_ensure_loaded();
    assert(g_loaded && !g_error && g_dict && F23->ja && F32->ja);
    int de = 0, db = 0; const char *derr = 0;
    ja_lang_info(&de, &db, &derr);
    assert(de == (int)count && db == n && !derr);

    /* drawing=0 (スクリプトからの値取得など) では必ず英語のまま */
    ja_lang_set_drawing(0);
    assert(!ja_lang_active());
    assert(!strcmp(T("Audio"), "Audio"));
    assert(!strcmp(T("Prefs"), "Prefs"));

    /* drawing=1 && enabled=1 では日本語を返す */
    ja_lang_set_drawing(1);
    assert(ja_lang_active());
    assert(!strcmp(T("Audio"), "音声"));
    assert(!strcmp(T("Prefs"), "設定"));
    assert(!strcmp(T("Language"), "表示言語"));
    assert(!strcmp(T("Japanese"), "日本語"));
    assert(!strcmp(T("English"), "English"));
    assert(!strcmp(T("%s is disabled."), "%s は無効です。"));
    assert(!strcmp(T("\x86 or Zoom In"), "\x86 か拡大ボタン"));
    assert(!strcmp(T("When you set \"ImageReview: Hold\", it will go to Play mode."),
                   "撮影画像の確認を「ホールド」にすると、再生モードに入る"));
    /* 未登録語・NULL・空文字はそのまま返す */
    const char *unk = "Unknown String XYZ";
    assert(T(unk) == unk && T(0) == 0 && !strcmp(T(""), ""));

    /* 英語へ切替 → 即英語に戻る */
    ja_lang_set_enabled(0);
    assert(!ja_lang_active() && !ja_lang_ui_active());
    assert(!strcmp(T("Audio"), "Audio"));
    assert(!strcmp(T("Language"), "Language"));
    assert(!strcmp(ja_translate_ui("Audio"), "Audio"));

    /* 日本語へ戻す → 即日本語に戻る */
    ja_lang_set_enabled(1);
    assert(ja_lang_active() && ja_lang_ui_active());
    assert(!strcmp(T("Audio"), "音声"));
    ja_lang_set_drawing(0);
    /* 描画中フラグが 0 でも ja_translate_ui は日本語を返し、T() は英語を返す */
    assert(!ja_lang_active() && ja_lang_ui_active());
    assert(!strcmp(T("Audio"), "Audio"));
    assert(!strcmp(ja_translate_ui("Audio"), "音声"));
    assert(!strcmp(ja_translate_ui("Soup Film"), "Soup フィルム"));
    assert(ja_translate_ui(unk) == unk && ja_translate_ui(0) == 0 && !strcmp(ja_translate_ui(""), ""));

    /* Prefs メニュー登録と警告更新 */
    ja_lang_menu_init();
    assert(menu_added_prefs == 1);

    /* 常駐フォント共有中の Japanese test: 終了後もフォントを解放しない */
    int res_blocks = live_blocks;
    act = 0; ticks = 0; menu = 1; ml_shutdown_requested = 0;
    ja_test_start(0, 0);
    task();
    assert(live_blocks == res_blocks && F23->ja && F32->ja && g_dict);

    /* 後片付け (ja_test の非共有テストのため一度解放) */
    ja_dict_unload();
    ja_font_unload(FONT_MED);
    ja_font_unload(FONT_LARGE);
    g_tried = 0;
    menu_redrawn = 0;
    canon_redrawn = 0;
    assert(live_blocks == blocks && open_files == 0);
}

/* テスト画面 */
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
    test_utf8_helpers();
    test_drawing();
    test_loading();
    test_dict_and_lang();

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
