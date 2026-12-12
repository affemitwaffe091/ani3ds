#ifndef ANI_SKIP_H
#define ANI_SKIP_H
#include <stddef.h>

enum { SKIP_OP, SKIP_ED, SKIP_COUNT };
typedef struct { double start, end, length; } skip_range;
typedef struct {
    skip_range range[SKIP_COUNT];
    unsigned used;
} skip_track;

int skip_url(char *out, size_t cap, const char *mal, const char *episode);
void skip_parse(skip_track *out, const char *body);
int skip_visible(const skip_track *track, int i, double duration);
double skip_target(skip_track *track, double pos, double duration);
#endif
