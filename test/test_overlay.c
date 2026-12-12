#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/letter.h"
#include "../src/overlay.h"

/* Stand in for a font with narrow Latin and full-width ideographs. */
static int glyph_calls;
const letter_t *letter_get(unsigned cp, int size)
{
    static letter_t g;
    assert(size > 0 && size <= LETTER_MAX);
    assert(cp != 0xfffd);
    glyph_calls++;
    g.advance = g.width = cp < 128 ? size/2 : size;
    g.left = 0;
    memset(g.alpha, cp == ' ' ? 0 : 15, sizeof g.alpha);
    return &g;
}

int main(void)
{
    static u16 pixels[400 * 240];
    const char cue[] = "字幕\nÜber die Welt — Привет\n四五六七八九十\nfinal line";
    for (int pct = 75; pct <= 200; pct += 25) {
        overlay_set_size(pct);
        int h, dirty;
        const u8 *mask = overlay_mask(cue, &h, &dirty);
        assert(dirty && h > 0 && h <= 128);
        assert(memchr(mask, 255, h * 400));
        int calls = glyph_calls;
        assert(overlay_mask(cue, &h, &dirty) == mask && !dirty);
        assert(calls == glyph_calls);
        for (int pos = 0; pos < 3; pos++) {
            overlay_set_position(pos);
            assert(overlay_y(h) >= 0 && overlay_y(h)+h <= 240);
            overlay_draw(pixels, cue);
        }
    }
    overlay_set_position(99);
    assert(overlay_position() == 0);
    int h, dirty;
    overlay_mask("汉字汉字汉字汉字汉字汉字汉字汉字汉字汉字", &h, &dirty);
    assert(h > 32 && h <= 128);
    overlay_mask(NULL, &h, &dirty);
    assert(dirty && !h);
    puts("UTF-8 wrapping, cue cache, size and placement passed");
}
