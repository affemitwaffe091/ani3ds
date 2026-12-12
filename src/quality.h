#ifndef ANI_QUALITY_H
#define ANI_QUALITY_H

enum { QUALITY_DEFAULT = 480 };

static inline int quality_toggle(int height)
{
    return height == 720 ? QUALITY_DEFAULT : 720;
}

/* Retired lower presets and missing settings use the New 3DS default. */
static inline int quality_load(int height)
{
    return height >= 720 ? 720 : QUALITY_DEFAULT;
}
#endif
