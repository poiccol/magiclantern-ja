/** \file
 * 日本語フォント (ML/FONTS/MPLUS23.MJF など) の読み込み。描画は rbf_font.c。
 *
 * ファイルは tools/ja/make_font.py で作る。壊れたファイルで描画がおかしな場所を
 * 読まないよう、使う前に大きさ・CRC・全部の字の並びと幅を確かめる。
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <stddef.h>
#include "dryos.h"
#include "bmp.h"
#include "ja_font.h"

#define MAX_CHARS 2000          /* これより多いファイルは壊れているとみなす */
#define CHUNK (16 * 1024)       /* カードから1回に読む量 */

/* 読み込んだあとにも残しておく空きメモリ */
#define KEEP_MALLOC (384 * 1024)
#define KEEP_SHARED (1024 * 1024)

extern int GetFreeMemForMalloc();
extern int GetFreeMemForAllocateMemory();
extern int GetSizeOfMaxRegion(int *max_region);

/* mem.c は、足りないと撮影用のメモリまで使って確保しようとする。そうなる前にやめる */
static int enough_memory(int size)
{
    int free = GetFreeMemForMalloc();
    if (free - size > KEEP_MALLOC && size < free / 4)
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
            crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320 : 0);
    }
    return crc;
}

/* ファイル全体を buf に読む。DMA 用のメモリは小さいもので済ませる */
static int read_font(const char *filename, uint8_t *buf, int size)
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

static int is_valid(const struct ja_font *ja, int size, int height)
{
    if (memcmp(ja->magic, "MLJF", 4) || ja->version != 1)
        return 0;
    if (ja->height != height || ja->stride != (height + 7) / 8)
        return 0;
    if (ja->count == 0 || ja->count > MAX_CHARS)
        return 0;
    if (size != (int) sizeof(*ja) + ja->count * (3 + ja->stride * height))
        return 0;

    const int crc_pos = offsetof(struct ja_font, crc);
    uint32_t crc = crc32_update(0xFFFFFFFF, (const uint8_t *) ja, crc_pos);
    crc = ~crc32_update(crc, (const uint8_t *) ja->codes, size - sizeof(*ja));
    if (crc != ja->crc)
        return 0;

    const uint8_t *widths = (const uint8_t *) &ja->codes[ja->count];
    for (int i = 0; i < ja->count; i++)
    {
        if (i > 0 && ja->codes[i] <= ja->codes[i - 1])
            return 0;
        if (widths[i] == 0 || widths[i] > ja->stride * 8)
            return 0;
    }
    return 1;
}

static font *rbf_of(int fontspec)
{
    return (font *) fontspec_font(fontspec)->bitmap;
}

const char *ja_font_load(int fontspec)
{
    font *f = rbf_of(fontspec);
    if (!f || !f->cTable)
        return "no base font";      /* 英字のフォントが読めず、内蔵フォントで代用している */
    if (f->ja)
        return 0;

    char filename[32];
    snprintf(filename, sizeof(filename), "ML/FONTS/MPLUS%d.MJF", f->hdr.height);

    uint32_t size = 0;
    if (FIO_GetFileSize(filename, &size) != 0)
        return "file not found";
    if (size <= sizeof(struct ja_font) || size > sizeof(struct ja_font) + MAX_CHARS * (3 + 5 * 40))
        return "bad file size";
    if (!enough_memory(size))
        return "not enough memory";

    struct ja_font *ja = malloc(size);
    if (!ja)
        return "not enough memory";

    const char *err = 0;
    if (!read_font(filename, (uint8_t *) ja, size))
        err = "read error";
    else if (!is_valid(ja, size, f->hdr.height))
        err = "file is damaged";

    if (err)
        free(ja);
    else
        f->ja = ja;
    return err;
}

void ja_font_unload(int fontspec)
{
    font *f = rbf_of(fontspec);
    if (!f || !f->ja)
        return;
    void *ja = (void *) f->ja;
    f->ja = 0;
    free(ja);
}

void ja_font_info(int fontspec, int *chars, int *bytes)
{
    font *f = rbf_of(fontspec);
    const struct ja_font *ja = f ? f->ja : 0;
    *chars = ja ? ja->count : 0;
    *bytes = ja ? (int) sizeof(*ja) + ja->count * (3 + ja->stride * ja->height) : 0;
}
