/** \file
 * 日本語メニュー翻訳 (ML/LANG/JA.MJL) と言語切替 (Prefs > Language)。
 *
 * 辞書は tools/ja/make_dict.py で作る。壊れたファイルで不正なアドレスを読まないよう、
 * 使う前に大きさ・CRC-32・ハッシュの昇順・オフセット範囲・NUL 終端をすべて確かめる。
 * フォントまたは辞書が無い・壊れている・メモリが足りないときは安全に英語のまま動く。
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <stddef.h>
#include <stdint.h>
#include "dryos.h"
#include "bmp.h"
#include "config.h"
#include "menu.h"
#include "ja_font.h"
#include "ja_lang.h"

#define JA_DICT_PATH       "ML/LANG/JA.MJL"
#define MAX_DICT_ENTRIES   4096
#define MAX_DICT_STR_SIZE  (256 * 1024)
#define MAX_DICT_FILE_SIZE (sizeof(struct ja_dict) + MAX_DICT_ENTRIES * sizeof(struct ja_dict_entry) + MAX_DICT_STR_SIZE)
#define CHUNK              (16 * 1024)

/* 読み込んだあとにも残しておく空きメモリ (ja_font.c と同じ基準) */
#define KEEP_MALLOC        (384 * 1024)
#define KEEP_SHARED        (1024 * 1024)

extern int GetFreeMemForMalloc();
extern int GetFreeMemForAllocateMemory();
extern int GetSizeOfMaxRegion(int *max_region);

struct ja_dict_entry {
    uint32_t hash_hi;
    uint32_t hash_lo;
    uint32_t offset;
};

struct ja_dict {
    char magic[4];      /* "MLJL" */
    uint8_t version;    /* 1 */
    uint8_t reserved[3];
    uint32_t count;
    uint32_t str_size;
    uint32_t crc;
    /* 続けて struct ja_dict_entry entries[count]、char strings[str_size] */
};

/* デフォルトは日本語 (1)。カードにフォントと辞書が揃っていれば自動で日本語になり、
 * 設定で English (0) にすれば即座に英語へ戻る。設定は ML/SETTINGS のみに保存。 */
static CONFIG_INT("menu.lang", menu_lang, 1);

static struct ja_dict *g_dict = 0;
static int g_dict_bytes = 0;
static int g_loaded = 0;
static int g_tried = 0;
static int g_drawing = 0;
static const char *g_error = 0;

static int enough_memory(int size)
{
    int free_m = GetFreeMemForMalloc();
    if (free_m - size > KEEP_MALLOC && size < free_m / 4)
        return 1;

    int region = 0;
    if (GetSizeOfMaxRegion(&region))
        return 0;
    return GetFreeMemForAllocateMemory() - size > KEEP_SHARED && region - size > 4096;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *p, int len)
{
    while (len--)
    {
        crc ^= *p++;
        for (int k = 0; k < 8; k++)
            crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0u);
    }
    return crc;
}

static int read_file_chunked(const char *filename, uint8_t *buf, int size)
{
    uint8_t *chunk = fio_malloc(CHUNK);
    if (!chunk)
        return 0;

    int pos = 0;
    FILE *f = FIO_OpenFile(filename, O_RDONLY | O_SYNC);
    if (f)
    {
        while (pos < size)
        {
            int n = MIN(CHUNK, size - pos);
            if (FIO_ReadFile(f, chunk, n) != n)
                break;
            memcpy(buf + pos, chunk, n);
            pos += n;
        }
        FIO_CloseFile(f);
    }
    fio_free(chunk);
    return pos == size;
}

static const struct ja_dict_entry *dict_entries(const struct ja_dict *d)
{
    return (const struct ja_dict_entry *)((const uint8_t *)d + sizeof(*d));
}

static const char *dict_strings(const struct ja_dict *d)
{
    return (const char *)((const uint8_t *)d + sizeof(*d) + d->count * sizeof(struct ja_dict_entry));
}

static int dict_is_valid(const struct ja_dict *d, uint32_t size)
{
    if (size <= sizeof(*d))
        return 0;
    if (memcmp(d->magic, "MLJL", 4) || d->version != 1)
        return 0;
    if (d->reserved[0] || d->reserved[1] || d->reserved[2])
        return 0;
    if (d->count == 0 || d->count > MAX_DICT_ENTRIES)
        return 0;
    if (d->str_size == 0 || d->str_size > MAX_DICT_STR_SIZE)
        return 0;

    uint32_t expect = (uint32_t)sizeof(*d)
                    + d->count * (uint32_t)sizeof(struct ja_dict_entry)
                    + d->str_size;
    if (size != expect)
        return 0;

    const int crc_pos = (int)offsetof(struct ja_dict, crc);
    uint32_t crc = crc32_update(0xFFFFFFFFu, (const uint8_t *)d, crc_pos);
    crc = ~crc32_update(crc, (const uint8_t *)d + sizeof(*d), (int)(size - sizeof(*d)));
    if (crc != d->crc)
        return 0;

    const char *strings = dict_strings(d);
    if (strings[d->str_size - 1] != '\0')
        return 0;

    const struct ja_dict_entry *e = dict_entries(d);
    for (uint32_t i = 0; i < d->count; i++)
    {
        if (i > 0)
        {
            if (e[i].hash_hi < e[i - 1].hash_hi ||
                (e[i].hash_hi == e[i - 1].hash_hi && e[i].hash_lo <= e[i - 1].hash_lo))
                return 0;
        }
        if (e[i].offset >= d->str_size)
            return 0;
    }
    return 1;
}

const char *ja_dict_load(void)
{
    if (g_dict)
        return 0;

    uint32_t size = 0;
    if (FIO_GetFileSize(JA_DICT_PATH, &size) != 0)
        return "dict not found";
    if (size <= sizeof(struct ja_dict) || size > MAX_DICT_FILE_SIZE)
        return "bad dict size";
    if (!enough_memory((int)size))
        return "not enough memory";

    struct ja_dict *d = malloc(size);
    if (!d)
        return "not enough memory";

    const char *err = 0;
    if (!read_file_chunked(JA_DICT_PATH, (uint8_t *)d, (int)size))
        err = "dict read error";
    else if (!dict_is_valid(d, size))
        err = "dict is damaged";

    if (err)
    {
        free(d);
        return err;
    }

    g_dict = d;
    g_dict_bytes = (int)size;
    return 0;
}

void ja_dict_unload(void)
{
    if (!g_dict)
        return;
    void *p = g_dict;
    g_dict = 0;
    g_dict_bytes = 0;
    g_loaded = 0;
    free(p);
}

void ja_lang_ensure_loaded(void)
{
    if (!menu_lang || g_loaded || g_tried)
        return;
    g_tried = 1;

    int c23 = 0, b23 = 0, c32 = 0, b32 = 0;
    ja_font_info(FONT_MED, &c23, &b23);
    ja_font_info(FONT_LARGE, &c32, &b32);
    int had23 = c23 > 0;
    int had32 = c32 > 0;

    const char *err = ja_font_load(FONT_MED);
    if (!err)
        err = ja_font_load(FONT_LARGE);
    if (!err)
        err = ja_dict_load();

    if (err)
    {
        /* 途中で失敗した場合は、今回確保した分を返してメモリを無駄にしない */
        ja_dict_unload();
        if (!had23) ja_font_unload(FONT_MED);
        if (!had32) ja_font_unload(FONT_LARGE);
        g_error = err;
        g_loaded = 0;
        return;
    }

    g_error = 0;
    g_loaded = 1;
}

void ja_lang_set_drawing(int drawing)
{
    g_drawing = drawing ? 1 : 0;
}

int ja_lang_active(void)
{
    return g_drawing && menu_lang && g_loaded && g_dict;
}

int ja_lang_ui_active(void)
{
    return menu_lang && g_loaded && g_dict;
}

int ja_lang_get_enabled(void)
{
    return menu_lang ? 1 : 0;
}

void ja_lang_set_enabled(int enabled)
{
    menu_lang = enabled ? 1 : 0;
    if (menu_lang && !g_loaded)
        g_tried = 0;
}

void ja_lang_info(int *entries, int *bytes, const char **err)
{
    if (entries) *entries = g_dict ? (int)g_dict->count : 0;
    if (bytes)   *bytes = g_dict_bytes;
    if (err)     *err = g_error;
}

static uint64_t fnv1a_64(const char *s)
{
    uint64_t h = 0xCBF29CE484222325ULL;
    const uint8_t *p = (const uint8_t *)s;
    while (*p)
    {
        h ^= *p++;
        h *= 0x100000001B3ULL;
    }
    return h;
}

static const char *ja_dict_lookup(const char *en)
{
    uint64_t h = fnv1a_64(en);
    uint32_t hi = (uint32_t)(h >> 32);
    uint32_t lo = (uint32_t)h;

    const struct ja_dict *d = g_dict;
    const struct ja_dict_entry *e = dict_entries(d);
    int left = 0;
    int right = (int)d->count - 1;

    while (left <= right)
    {
        int mid = left + (right - left) / 2;
        if (e[mid].hash_hi == hi)
        {
            if (e[mid].hash_lo == lo)
                return dict_strings(d) + e[mid].offset;
            if (e[mid].hash_lo < lo)
                left = mid + 1;
            else
                right = mid - 1;
        }
        else if (e[mid].hash_hi < hi)
        {
            left = mid + 1;
        }
        else
        {
            right = mid - 1;
        }
    }
    return en;
}

const char *ja_translate(const char *en)
{
    if (!en || !en[0] || !ja_lang_active())
        return en;
    return ja_dict_lookup(en);
}

const char *ja_translate_ui(const char *en)
{
    if (!en || !en[0] || !ja_lang_ui_active())
        return en;
    return ja_dict_lookup(en);
}

int ja_has_non_ascii(const char *s)
{
    if (!s)
        return 0;
    const uint8_t *p = (const uint8_t *)s;
    while (*p)
    {
        if (*p >= 0xC2 && *p <= 0xF4)
            return 1;
        p++;
    }
    return 0;
}

void ja_utf8_trim(char *s)
{
    if (!s)
        return;
    int len = (int)strlen(s);
    if (len == 0)
        return;

    int i = len - 1;
    int cont = 0;
    while (i > 0 && (((uint8_t)s[i]) & 0xC0) == 0x80 && cont < 3)
    {
        i--;
        cont++;
    }
    uint8_t lead = (uint8_t)s[i];
    if (lead >= 0xC2 && lead <= 0xF4)
    {
        int expected = lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        if (len - i < expected)
            s[i] = '\0';
    }
}

static MENU_SELECT_FUNC(ja_lang_select)
{
    ja_lang_set_enabled(!menu_lang);
}

static MENU_UPDATE_FUNC(ja_lang_update)
{
    if (menu_lang && !g_loaded && g_error)
    {
        MENU_SET_WARNING(MENU_WARN_NOT_WORKING, "Japanese unavailable (%s).", g_error);
    }
}

static struct menu_entry ja_lang_menu[] = {
    {
        .name    = "Language",
        .priv    = &menu_lang,
        .max     = 1,
        .choices = CHOICES("English", "Japanese"),
        .select  = ja_lang_select,
        .update  = ja_lang_update,
        .help    = "Switch ML menu language between Japanese and English.",
    },
};

void ja_lang_menu_init(void)
{
    menu_add("Prefs", ja_lang_menu, COUNT(ja_lang_menu));
}
