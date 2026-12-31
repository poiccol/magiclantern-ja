/* 英字と ML の記号の表示が変わっていないことを確かめる。
 * 変更前と変更後の rbf_font.c でそれぞれ動かし、run.py が出力を比べる。 */
#include "host.h"

static uint32_t seed = 1;
static int rnd(int n) { seed = seed * 1103515245 + 12345; return (seed >> 8) % n; }

int main()
{
    _load_fonts();
    uint32_t hash = 2166136261u;
    #define MIX(v) (hash = (hash ^ (uint32_t)(v)) * 16777619u)

    for (int n = 0; n < 60000; n++)
    {
        /* 0x01〜0x9F、0xA0〜0xC1、0xF5〜0xFF: UTF-8 の1バイト目にならない全部のバイト */
        char s[80];
        int len = rnd(60), mode = rnd(4);
        for (int i = 0; i < len; i++)
        {
            int c = mode == 0 ? 32 + rnd(95) : mode == 1 ? 1 + rnd(0x9F) : mode == 2 ? "a i\n*m\t"[rnd(7)] : 1 + rnd(255);
            s[i] = c >= 0xC2 && c <= 0xF4 ? 0x80 + rnd(32) : c;
        }
        s[len] = 0;

        int id = rnd(8);
        font *f = (font *) font_dynamic[id].bitmap;
        uint32_t spec = FONT_DYN(id, rnd(256), rnd(8) ? rnd(256) : NO_BG_ERASE) | rnd(4) << 24
                      | (rnd(3) ? 0 : SHADOW_MASK) | (rnd(2) ? FONT_ALIGN_FILL : 0)
                      | (rnd(2) ? FONT_TEXT_WIDTH((uint32_t) rnd(700)) : 0);
        int max = rnd(800);
        MIX(rbf_str_width(f, s));
        MIX(rbf_str_clipped_width(f, s, max));
        MIX(rbf_strlen_clipped(f, s, max));
        MIX(rbf_draw_string(f, rnd(300), rnd(420), s, spec));
        if (n % 20 == 0)
        {
            for (size_t i = 0; i < sizeof(screen); i++) MIX(screen[i]);
            memset(screen, 0, sizeof(screen));
            printf("%d %08x\n", n, hash);
        }
    }
}
