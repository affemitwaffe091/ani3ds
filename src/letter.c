/* Rasterize the console's shared font directly. Neither screen needs a new
 * GPU command list just to update controls or a subtitle cue. */
#include <3ds.h>
#include <string.h>
#include "letter.h"

extern const u8 default_font_bin[];

static unsigned coverage(const TGLP_s *t, const u8 *sheet, unsigned x, unsigned y)
{
    if (x >= t->sheetWidth || y >= t->sheetHeight) return 0;
    unsigned pos = ((y / 8) * (t->sheetWidth / 8) + x / 8) * 64 +
        (x & 1) + 2*(y & 1) + 2*(x & 2) + 4*(y & 2) + 4*(x & 4) + 8*(y & 4);
    if (t->sheetFmt == GPU_A4 && pos/2 < t->sheetSize)
        return (sheet[pos/2] >> ((pos & 1) * 4)) & 15;
    if (t->sheetFmt == GPU_A8 && pos < t->sheetSize) return sheet[pos] >> 4;
    return 0;
}

static int raster(letter_t *g)
{
    static CFNT_s *font;
    static int checked;
    if (!checked) { font = fontGetSystemFont(); checked = 1; }
    if (!font) return 0;
    TGLP_s *t = fontGetGlyphInfo(font);
    if (!t || !t->cellHeight || (t->sheetFmt != GPU_A4 && t->sheetFmt != GPU_A8)) return 0;
    int index = fontGlyphIndexFromCodePoint(font, g->code <= 0xffff ? g->code : '?');
    if (index < 0 || index == font->finf.alterCharIndex) index = fontGlyphIndexFromCodePoint(font, '?');
    if (index < 0) return 0;
    fontGlyphPos_s pos;
    fontCalcGlyphPos(&pos, font, index, 0, 1, 1);
    if (pos.sheetIndex < 0 || pos.sheetIndex >= t->nSheets) return 0;
    int x0 = (int)(pos.texcoord.left * t->sheetWidth + .5f);
    int y0 = (int)((1 - pos.texcoord.top) * t->sheetHeight + .5f);
    const u8 *sheet = fontGetGlyphSheetTex(font, pos.sheetIndex);
    float scale = (float)g->size / t->cellHeight;
    g->advance = (int)(pos.xAdvance * scale + .5f);
    if (g->advance < 1) g->advance = 1;
    g->left = (int)(pos.xOffset * scale);
    g->width = (int)(pos.width * scale + .5f);
    if (g->width > LETTER_MAX) g->width = LETTER_MAX;
    for (int y = 0; y < g->size; y++) {
        int a = y * t->cellHeight / g->size;
        int b = (y + 1) * t->cellHeight / g->size;
        for (int x = 0; x < g->width; x++) {
            int l = x * (int)pos.width / g->width;
            int r = (x + 1) * (int)pos.width / g->width;
            unsigned sum = 0, count = 0;
            for (int j = a; j < b || j == a; j++)
                for (int i = l; i < r || i == l; i++) {
                    sum += coverage(t, sheet, x0+i, y0+j);
                    count++;
                }
            g->alpha[y][x] = (sum + count/2) / count;
        }
    }
    return 1;
}

const letter_t *letter_get(unsigned cp, int size)
{
    static letter_t cache[256];
    if (size < 1) size = 1;
    if (size > LETTER_MAX) size = LETTER_MAX;
    letter_t *g = &cache[(cp * 37 + size * 53) & 255];
    if (g->code == cp && g->size == size) return g;
    g->code = cp;
    g->size = size;
    if (!raster(g)) {
        const u8 *bitmap = default_font_bin + (cp < 128 ? cp : '?') * 8;
        g->left = 0;
        g->advance = g->width = (size * 2 + 2) / 3;
        for (int y = 0; y < size; y++)
            for (int x = 0; x < g->width; x++)
                g->alpha[y][x] = bitmap[y * 8 / size] & (128 >> (x * 8 / g->width)) ? 15 : 0;
    }
    return g;
}
