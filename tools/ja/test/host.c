#include <stdarg.h>
#include "host.h"
#undef malloc
#undef free

uint32_t ml_refresh_display_needed;
uint8_t screen[960 * 540];
int fail_malloc, live_blocks, open_files, short_read, outside;

void *guard_malloc(size_t size)
{
    if (fail_malloc && --fail_malloc == 0)
        return 0;
    size_t page = getpagesize();
    size_t len = (size + page - 1) / page * page;
    uint8_t *p = mmap(0, len + 2 * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    assert(p != MAP_FAILED);
    ((size_t *) p)[0] = len;
    memset(p + page, 0xA5, len);        /* 初期化していない中身を使ったらわかるように */
    assert(!mprotect(p + page + len, page, PROT_NONE));
    live_blocks++;
    return p + page + ((len - size) & ~7);      /* ずれは最大7バイト */
}

void guard_free(void *ptr)
{
    if (!ptr) return;
    size_t page = getpagesize();
    uint8_t *p = (uint8_t *) ((uintptr_t) ptr / page * page) - page;
    munmap(p, ((size_t *) p)[0] + 2 * page);
    live_blocks--;
}

FILE *FIO_OpenFile(const char *name, unsigned mode)
{
    FILE *f = fopen(name, "rb");
    if (f) open_files++;
    return f;
}
int FIO_ReadFile(FILE *f, void *p, size_t n)
{
    int r = fread(p, 1, n, f);
    if (short_read && --short_read == 0) return r - 1;
    return r;
}
void FIO_CloseFile(FILE *f) { fclose(f); open_files--; }
int64_t FIO_SeekSkipFile(FILE *f, int64_t pos, int whence) { return fseek(f, pos, whence); }
int FIO_GetFileSize(const char *name, uint32_t *size)
{
    FILE *f = fopen(name, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fclose(f);
    return 0;
}

uint8_t *bmp_vram(void) { return screen + BMP_HDMI_OFFSET; }
void bmp_putpixel_fast(uint8_t *b, int x, int y, uint8_t c)
{
    uint8_t *p = b + x + y * BMPPITCH;
    if (p < screen || p >= screen + sizeof(screen)) { outside++; return; }
    *p = c;
}
void bmp_fill(uint8_t c, int x, int y, int w, int h)
{
    for (int j = MAX(y, BMP_H_MINUS); j < MIN(y + h, BMP_H_PLUS); j++)
        for (int i = MAX(x, BMP_W_MINUS); i < MIN(x + w, BMP_W_PLUS); i++)
            bmp_putpixel_fast(bmp_vram(), i, j, c);
}
void bmp_draw_rect(int c, int x, int y, int w, int h)
{
    bmp_fill(c, x, y, w, 1);
    bmp_fill(c, x, y + h - 1, w, 1);
    bmp_fill(c, x, y, 1, h);
    bmp_fill(c, x + w - 1, y, 1, h);
}
int bfnt_char_get_width(int c) { return c >= 32 && c < 127 ? 20 + c % 7 : 0; }
int bfnt_draw_char(int c, int x, int y, int fg, int bg)
{
    bmp_fill(c, x, y, 15, 30);
    return bfnt_char_get_width(c);
}
void beep(void) {}
int bmp_printf(uint32_t fontspec, int x, int y, const char *fmt, ...)
{
    char buf[192];      /* src/bmp.c と同じ大きさ */
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    return rbf_draw_string((font *) fontspec_font(fontspec)->bitmap, x, y, buf, fontspec);
}
