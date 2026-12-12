/* UTF-8 subtitles. Rasterize only when the cue or requested size changes. */
#include <3ds.h>
#include <string.h>
#include "overlay.h"
#include "letter.h"

#define W 400
#define H 240
#define MAXL 4
#define MAX_PCT 200
#define MASK_H (MAXL * (LETTER_MAX + 2) + 2)

static u8 g_mask[MASK_H][W];      /* high nibble: text coverage 0-15, low nibble: outline 0-15 */
static const char *g_cur;          /* cue currently in the mask */
static int g_rows;                 /* mask height in use */
static int g_pct = 100;            /* text size in percent of the 8x8 font */
static int g_force;                /* size changed: rebuild even if the cue is the same */

/* outline: the strongest text coverage in the 3x3 neighbourhood, into the low nibble */
static void outline(int rows)
{
    static u8 t[MASK_H][W];
    for (int y = 0; y < rows; y++)
        for (int x = 0; x < W; x++) t[y][x] = g_mask[y][x] >> 4;
    for (int y = 0; y < rows; y++)
        for (int x = 0; x < W; x++) {
            int o = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    int yy = y + dy, xx = x + dx;
                    if (yy >= 0 && yy < rows && xx >= 0 && xx < W && t[yy][xx] > o) o = t[yy][xx];
                }
            g_mask[y][x] |= o;
        }
}

/* Fit by pixel advances. Break on words where possible and never split
 * a UTF-8 sequence, including in scripts without spaces. */
static const char *fit_line(const char *p, int size, int *width)
{
    const char *start = p, *space = NULL;
    int before = 0;
    *width = 0;
    while (*p && *p != '\n') {
        const char *at = p;
        unsigned cp = letter_next(&p);
        if (cp == ' ') { space = at; before = *width; }
        int advance = letter_get(cp, size)->advance;
        if (*width + advance > W - 8 && at != start) {
            if (space && space != start) { *width = before; return space; }
            return at;
        }
        *width += advance;
    }
    return p;
}

static void build(const char *text)
{
    memset(g_mask, 0, sizeof g_mask);
    g_cur = text;
    g_rows = 0;
    if (!text) return;
    int size = (14 * g_pct + 50) / 100;
    for (int line = 0; line < MAXL; line++) {
        while (*text == ' ' || *text == '\n') text++;
        if (!*text) break;
        int w;
        const char *end = fit_line(text, size, &w);
        int x = (W - w) / 2, y = 1 + line * (size + 2);
        while (text < end) {
            const letter_t *g = letter_get(letter_next(&text), size);
            for (int j = 0; j < size; j++)
                for (int i = 0; i < g->width; i++) {
                    int xx = x + g->left + i;
                    if ((unsigned)xx >= W) continue;
                    u8 value = g->alpha[j][i] << 4;
                    if (value > g_mask[y+j][xx]) g_mask[y+j][xx] = value;
                }
            x += g->advance;
        }
        g_rows = y + size + 1;
    }
    outline(g_rows);
}

void overlay_set_size(int pct)
{
    if (pct < OVERLAY_MIN_PCT) pct = OVERLAY_MIN_PCT;
    if (pct > MAX_PCT) pct = MAX_PCT;
    if (pct != g_pct) { g_pct = pct; g_force = 1; }
}

int overlay_size(void) { return g_pct; }

static int position;
void overlay_set_position(int value) { position = value >= 0 && value <= 2 ? value : 0; }
int overlay_position(void) { return position; }
int overlay_y(int rows)
{
    /* Leave room for captions already present in the video. */
    return position == 2 ? 8 : H - rows - (position == 1 ? 44 : 4);
}

void overlay_draw(u16 *fb, const char *text)
{
    if (text != g_cur || g_force) { build(text); g_force = 0; }
    if (!g_rows) return;
    int y0 = overlay_y(g_rows);
    for (int x = 0; x < W; x++) {
        u16 *col = fb + x * H;
        for (int r = 0; r < g_rows; r++) {
            u8 m = g_mask[r][x];
            if ((m >> 4) >= 8) col[H - 1 - (y0 + r)] = 0xFFFF;
            else if ((m & 15) >= 8) col[H - 1 - (y0 + r)] = 0x0000;
        }
    }
}

const u8 *overlay_mask(const char *text, int *rows, int *changed)
{
    static int dirty = 1;
    if (text != g_cur || g_force) { build(text); g_force = 0; dirty = 1; }
    *changed = dirty;
    dirty = 0;
    *rows = g_rows;
    return &g_mask[0][0];
}

void overlay_reset(void) { build(NULL); }
