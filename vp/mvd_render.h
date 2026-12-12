#ifndef ANI3DS_MVD_RENDER_H
#define ANI3DS_MVD_RENDER_H

#include <3ds.h>

/* A render call can deliver a picture while returning BUSY. Calling it
 * again with the same destination can consume and overwrite that picture. */
static inline int mvd_poll_picture(void *ctx, int (*interrupted)(void *),
                                   Result (*render)(void *), int (*written)(void *, int),
                                   Result *status)
{
    for (int poll = 0; poll < 500 && !interrupted(ctx); poll++) {
        *status = render(ctx);
        if (interrupted(ctx)) return 0;
        if (*status != MVD_STATUS_BUSY)
            return (*status == MVD_STATUS_OK || *status == 0) && written(ctx, 0);
        if (written(ctx, 1)) return 1;
        svcSleepThread(200000);
    }
    return 0;
}

typedef enum {
    MVD_UNPOLLED, MVD_EMPTY, MVD_PICTURE, MVD_BUSY_PICTURE, MVD_ABORTED
} mvd_output;

/* A BUSY picture stays private until a render to a different destination
 * finishes or writes its own complete picture. Save that result for the
 * next drain, including an empty reply. Publishing advances the ring tail
 * by exactly one, so the lookahead becomes the next destination in place. */
static inline int mvd_next_picture(void *ctx, mvd_output *next,
                                   mvd_output (*poll_slot)(void *, int))
{
    mvd_output current = *next;
    *next = MVD_UNPOLLED;
    if (current == MVD_UNPOLLED) current = poll_slot(ctx, 0);
    if (current == MVD_BUSY_PICTURE) {
        *next = poll_slot(ctx, 1);
        return *next != MVD_ABORTED;
    }
    return current == MVD_PICTURE;
}

#endif
