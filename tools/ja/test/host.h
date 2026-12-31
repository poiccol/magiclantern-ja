/* rbf_font.c / ja_font.c / ja_test.c を Mac で動かすための代わりの部品。run.py が使う */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <sys/mman.h>
#include <unistd.h>

#define FAST
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#define ABS(a) ((a) > 0 ? (a) : -(a))
#define SGN(a) ((a) == 0 ? 0 : (a) > 0 ? 1 : -1)
#define COUNT(x) ((int)(sizeof(x) / sizeof((x)[0])))
#define streq(a,b) (!strcmp(a,b))
#define DryosDebugMsg(...) do {} while (0)

/* 本物の bmp.h から取り出した #define と、本物の rbf_font.h */
#include "bmp_defs.h"
struct font { unsigned height, width; unsigned *bitmap; };
#include "rbf_font.h"

extern struct font font_dynamic[MAX_DYN_FONTS + 1];
static inline struct font *fontspec_font(uint32_t f) { return &font_dynamic[FONT_ID(f) % COUNT(font_dynamic)]; }
static inline uint32_t fontspec_height(uint32_t f) { return fontspec_font(f)->height; }
#define BFNT_CHAR_CODES 1
#define BFNT_BITMAP_OFFSET 1
#define BFNT_BITMAP_DATA 1

/* メモリ: 終わりのすぐ後ろ が触れないページになるように確保する */
void *guard_malloc(size_t size);
void guard_free(void *p);
extern int fail_malloc;         /* n 回目の確保を失敗させる (0 = させない) */
extern int live_blocks;
#define malloc guard_malloc
#define free guard_free
#define fio_malloc guard_malloc
#define fio_free guard_free

/* ファイル */
FILE *FIO_OpenFile(const char *name, unsigned mode);
int FIO_ReadFile(FILE *f, void *p, size_t n);
void FIO_CloseFile(FILE *f);
int64_t FIO_SeekSkipFile(FILE *f, int64_t pos, int whence);
int FIO_GetFileSize(const char *name, uint32_t *size);
#define O_RDONLY 0
#define O_SYNC 0
extern int open_files, short_read;

/* 画面: 960x540。範囲の外への書き込みは捨てて outside に数える */
extern uint8_t screen[960 * 540];
extern int outside;
uint8_t *bmp_vram(void);
void bmp_putpixel_fast(uint8_t *b, int x, int y, uint8_t c);
void bmp_fill(uint8_t c, int x, int y, int w, int h);
void bmp_draw_rect(int c, int x, int y, int w, int h);
int bmp_printf(uint32_t fontspec, int x, int y, const char *fmt, ...);
int bfnt_draw_char(int c, int x, int y, int fg, int bg);
int bfnt_char_get_width(int c);
void beep(void);
