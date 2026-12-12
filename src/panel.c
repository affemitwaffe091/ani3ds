/* Playback controls own only the single-buffered RGB565 bottom screen.
 * Leave the top screen, Citro3D queue and video textures to the player. */
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "panel.h"
#include "letter.h"
#include "overlay.h"

#define COLOR(c) (u16)((((c) >> 8) & 0xf800) | (((c) >> 5) & 0x7e0) | (((c) >> 3) & 31))
#define BG COLOR(0x10111f)
#define CARD COLOR(0x21233b)
#define EDGE COLOR(0x393c59)
#define WHITE COLOR(0xf6f6ff)
#define DIM COLOR(0xb4b7d1)
#define LILAC COLOR(0xb8a5ff)
#define MINT COLOR(0x69e4c4)
#define ACCENT COLOR(0x8460ed)

static struct {
    panel_drag drag;
    const char *episode;
    const skip_track *track;
    double duration;
    u64 battery_at, last_drag;
    u8 battery, charging;
    int battery_valid;
} panel;
/* Compose offscreen so the LCD never scans a half-cleared panel. */
static u16 fb[320 * 240];

static void rect(int x, int y, int w, int h, u16 color)
{
    for (int i = x; i < x+w; i++) {
        u16 *col = fb + i*240 + 240-y-h;
        for (int j = 0; j < h; j++) col[j] = color;
    }
}

static void round_box(int x, int y, int w, int h, int r, u16 color)
{
    rect(x+r, y, w-2*r, h, color);
    int dy = r;
    for (int i = 0; i < r; i++) {
        while (dy && (r-i)*(r-i) + (r-dy)*(r-dy) <= r*r) dy--;
        int inset = dy+1;
        rect(x+i, y+inset, 1, h-2*inset, color);
        rect(x+w-1-i, y+inset, 1, h-2*inset, color);
    }
}

static u16 blend(u16 a, u16 b, unsigned k)
{
    unsigned v = 15-k;
    return (((a>>11)*v + (b>>11)*k)/15 << 11) |
           ((((a>>5)&63)*v + ((b>>5)&63)*k)/15 << 5) |
           (((a&31)*v + (b&31)*k)/15);
}

static int width(const char *s, int size)
{
    int w = 0;
    while (*s) w += letter_get(letter_next(&s), size)->advance;
    return w;
}

static void text(int x, int y, int limit, int size, u16 color, const char *s)
{
    int clip = x + limit;
    while (*s) {
        const letter_t *g = letter_get(letter_next(&s), size);
        if (x + g->advance > clip) break;
        for (int col = 0; col < g->width; col++) {
            int xx = x+g->left+col;
            if ((unsigned)xx >= 320 || xx >= clip) continue;
            for (int j = 0; j < size; j++) {
                int alpha = g->alpha[j][col];
                if (!alpha || (unsigned)(y+j) >= 240) continue;
                u16 *pixel = &fb[xx*240 + 239-y-j];
                *pixel = blend(*pixel, color, alpha);
            }
        }
        x += g->advance;
    }
}

static void center(int x, int y, int size, u16 color, const char *s)
{
    int w = width(s, size);
    text(x-w/2, y, w, size, color, s);
}

static void triangle(int x, int y, int r)
{
    for (int i = 0; i < 2*r; i++) {
        int h = r-i/2;
        rect(x-r+i, y-h, 1, 2*h, WHITE);
    }
}

static void clock_text(char *b, int seconds)
{
    if (seconds < 0) seconds = 0;
    snprintf(b, 24, "%d:%02d", seconds/60, seconds%60);
}

static void setting(int y, int active, const char *button, const char *label, int value)
{
    if (button) {
        round_box(10, y, 103, 36, 10, active ? COLOR(0x372e60) : CARD);
        center(61, y+10, 15, active ? LILAC : WHITE, button);
    }
    round_box(120, y, 190, 36, 10, CARD);
    rect(162, y+8, 1, 20, EDGE);
    rect(265, y+8, 1, 20, EDGE);
    rect(134, y+17, 14, 2, LILAC);
    rect(280, y+17, 14, 2, LILAC);
    rect(286, y+11, 2, 14, LILAC);
    char b[32];
    snprintf(b, sizeof b, "%s  %d%%", label, value);
    center(214, y+11, 14, WHITE, b);
}

void panel_draw(const vp_state *s)
{
    if (g_bot_off) return;
    u8 *screen = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    if (!screen) return;
    if (osGetTime() >= panel.battery_at) {
        /* PTMU only reports 0-5 bars. Read the actual percentage from
         * MCU instead, as Rosalina does. Never invent a percentage. */
        u8 percent = 0;
        Result rc = mcuHwcInit();
        if (R_SUCCEEDED(rc)) {
            rc = MCUHWC_GetBatteryLevel(&percent);
            mcuHwcExit();
        }
        panel.battery_valid = R_SUCCEEDED(rc) && percent <= 100;
        if (panel.battery_valid) panel.battery = percent;
        u8 charging = 0;
        if (R_SUCCEEDED(PTMU_GetBatteryChargeState(&charging)))
            panel.charging = charging != 0;
        else panel.charging = 0;
        if (!panel.battery_at)
            app_log("battery: MCU %08lx, %d%%, charging=%d",
                    (unsigned long)rc, panel.battery_valid ? panel.battery : -1,
                    panel.charging);
        panel.battery_at = osGetTime() + 30000;
    }
    panel.duration = s->dur;
    rect(0, 0, 320, 240, BG);
    if (width(g_show.title, 18) > 154) {
        text(14, 6, 136, 18, WHITE, g_show.title);
        text(150, 6, 20, 18, WHITE, "...");
    } else text(14, 6, 154, 18, WHITE, g_show.title);
    round_box(175, 3, 91, 28, 9, g_autoskip ? ACCENT : CARD);
    center(220, 9, 14, g_autoskip ? WHITE : DIM, g_autoskip ? "Skip ON" : "Skip OFF");
    u16 battery_color = panel.battery_valid && panel.battery <= 15 ?
                        COLOR(0xff906e) : panel.charging ? MINT : DIM;
    round_box(275, 7, 37, 21, 4, battery_color);
    round_box(277, 9, 33, 17, 2, BG);
    rect(313, 13, 3, 9, battery_color);
    char battery_text[8];
    if (panel.battery_valid)
        snprintf(battery_text, sizeof battery_text, "%u%%", (unsigned)panel.battery);
    else strcpy(battery_text, "--");
    int battery_size = 13;
    while (battery_size > 8 && width(battery_text, battery_size) > 31)
        battery_size--;
    center(293, 7 + (21 - battery_size)/2, battery_size,
           panel.battery_valid && panel.battery <= 15 ? COLOR(0xff906e) : WHITE,
           battery_text);
    if (panel.charging) center(270, 11, 10, MINT, "+");
    char b[100];
    snprintf(b, sizeof b, "Ep %s  /  %s", panel.episode, !strcmp(g_mode,"dub") ? "Dub" : "Sub");
    text(15, 33, 99, 13, LILAC, b);
    if (s->height) {
        snprintf(b, sizeof b, "%dp   %d fps   %ds buffer", s->height, s->fps_drawn, (int)s->buffered);
        text(305-width(b,13), 33, 150, 13, DIM, b);
    }
    double preview = panel.drag.dragging ? panel.drag.target : s->seek_to;
    double at = preview >= 0 ? preview : s->pos;
    int pos = s->dur > 0 ? (int)(288 * at / s->dur) : 0;
    int buf = s->dur > 0 ? (int)(288 * (s->pos+s->buffered) / s->dur) : 0;
    pos = pos < 0 ? 0 : pos > 288 ? 288 : pos;
    buf = buf < 0 ? 0 : buf > 288 ? 288 : buf;
    rect(16, 57, 288, 5, EDGE);
    rect(16, 57, buf, 5, COLOR(0x666989));
    rect(16, 57, pos, 5, LILAC);
    /* Keep both ranges visible over the played and buffered portions. */
    for (int i = 0; i < SKIP_COUNT; i++) {
        if (!skip_visible(panel.track, i, s->dur)) continue;
        const skip_range *r = &panel.track->range[i];
        u16 color = i == SKIP_OP ? COLOR(0xffbf55) : COLOR(0x49d5ff);
        int start = (int)(288 * r->start / s->dur);
        int end = r->end >= s->dur ? 288 : (int)(288 * r->end / s->dur);
        rect(16+start, 55, end > start ? end-start : 1, 9, color);
        center(121+25*i, 33, 13, color, i == SKIP_OP ? "OP" : "ED");
    }
    round_box(10+pos, 53, 12, 12, 6, WHITE);
    clock_text(b, (int)at);
    text(14, 69, 86, 14, preview >= 0 ? LILAC : WHITE, b);
    clock_text(b, (int)s->dur);
    if (s->dur <= 0) strcpy(b,"--:--");
    text(306-width(b,14), 69, 86, 14, DIM, b);
    center(160, 69, 13, preview >= 0 ? LILAC : MINT, preview >= 0 ? "Seek to" :
           s->paused ? "Paused" : s->buffering ? "Buffering" : "Playing");
    for (int i = 0; i < 5; i++)
        round_box(12+62*i, 96, 48, 44, 13, CARD);
    rect(29, 111, 14, 14, WHITE);
    center(98, 109, 17, WHITE, "-10");
    round_box(132, 90, 56, 56, 28, ACCENT);
    if (s->paused) triangle(162, 118, 10);
    else { rect(152, 108, 6, 20, WHITE); rect(162, 108, 6, 20, WHITE); }
    center(222, 109, 17, WHITE, "+10");
    triangle(282, 118, 8);
    rect(291, 110, 3, 16, WHITE);
    static const char *places[] = {"Low", "Lift", "Top"};
    round_box(10, 151, 49, 36, 10, g_subs_on ? ACCENT : CARD);
    center(34, 161, 15, g_subs_on ? WHITE : DIM, "CC");
    round_box(64, 151, 49, 36, 10, CARD);
    center(88, 161, 15, WHITE, places[overlay_position()]);
    setting(151, 0, NULL, "Size", g_subsize);
    setting(193, g_wide, g_wide ? "800 px" : "400 px", "Vol", vp_gain);
    memcpy(screen, fb, sizeof fb);
    GSPGPU_FlushDataCache(screen, sizeof fb);
}

int panel_dragging(void) { return panel.drag.dragging; }

void panel_open(const char *episode, const skip_track *track)
{
    memset(&panel, 0, sizeof panel);
    panel.episode = episode;
    panel.track = track;
    vp_state loading = {.buffering = 1, .seek_to = -1};
    panel_draw(&loading);
}

panel_action panel_input(u32 keys, double *seek, int *refresh)
{
    int held = (hidKeysHeld() & KEY_TOUCH) != 0;
    touchPosition t = {0};
    if (held || (keys & KEY_TOUCH)) hidTouchRead(&t);
    panel_action a = panel_event(&panel.drag, keys & KEY_TOUCH, held,
                                 t.px, t.py, g_bot_off, panel.duration, seek);
    if (panel.drag.dragging && osGetTime() - panel.last_drag >= 50) {
        panel.last_drag = osGetTime();
        *refresh = 1;
    }
    if (a || *seek >= 0) *refresh = 1;
    return a;
}
