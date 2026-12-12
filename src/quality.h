#ifndef ANI_QUALITY_H
#define ANI_QUALITY_H
static inline int quality_step(int height, int direction)
{
    if (direction < 0) return height == 720 ? 480 : height == 480 ? 360 : 720;
    return height == 360 ? 480 : height == 480 ? 720 : 360;
}

static inline int quality_load(int height)
{
    return height == 360 ? 360 : height >= 720 ? 720 : 480;
}
#endif
