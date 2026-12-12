#ifndef ANI_PANEL_INPUT_H
#define ANI_PANEL_INPUT_H

typedef enum {
    PANEL_NONE, PANEL_WAKE, PANEL_SKIP, PANEL_STOP, PANEL_BACK, PANEL_PAUSE, PANEL_FORWARD,
    PANEL_NEXT, PANEL_SUBS, PANEL_POSITION, PANEL_SMALLER, PANEL_RESET, PANEL_LARGER,
    PANEL_WIDTH, PANEL_QUIETER, PANEL_VOLUME, PANEL_LOUDER
} panel_action;

typedef struct {
    int dragging;
    double target;
} panel_drag;

/* Pressed starts a gesture. A drag owns the stylus until release, even if it
 * leaves the timeline. A wake gesture never operates a hidden control. */
static inline panel_action panel_event(panel_drag *d, int pressed, int held,
                                       int x, int y, int off, double dur, double *seek)
{
    if (off) { d->dragging = 0; return pressed ? PANEL_WAKE : PANEL_NONE; }
    if (pressed) d->dragging = y >= 49 && y < 90 && dur > 1;
    if (d->dragging) {
        if (held || pressed) {
            double ratio = x <= 16 ? 0 : x >= 304 ? 1 : (x - 16) / 288.0;
            d->target = ratio * dur;
            if (d->target > dur - 1) d->target = dur - 1;
        } else {
            *seek = d->target;
            d->dragging = 0;
        }
        return PANEL_NONE;
    }
    if (!pressed || x < 8 || x >= 312) return PANEL_NONE;
    if (x >= 174 && x < 268 && y < 33) return PANEL_SKIP;
    if (y >= 93 && y < 146)
        return x < 65 ? PANEL_STOP : x < 128 ? PANEL_BACK : x < 192 ? PANEL_PAUSE :
               x < 255 ? PANEL_FORWARD : PANEL_NEXT;
    if (y >= 150 && y < 188)
        return x < 62 ? PANEL_SUBS : x < 116 ? PANEL_POSITION : x < 164 ? PANEL_SMALLER :
               x < 264 ? PANEL_RESET : PANEL_LARGER;
    if (y >= 192 && y < 230)
        return x < 116 ? PANEL_WIDTH : x < 164 ? PANEL_QUIETER :
               x < 264 ? PANEL_VOLUME : PANEL_LOUDER;
    return PANEL_NONE;
}
#endif
