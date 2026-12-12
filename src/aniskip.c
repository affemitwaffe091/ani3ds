#include "aniskip.h"
#include "js.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int positive_id(const char *s)
{
    if (!s || !*s || strlen(s) > 9 || s[0] == '0') return 0;
    return s[strspn(s, "0123456789")] == 0;
}

int skip_url(char *out, size_t cap, const char *mal, const char *episode)
{
    if (!positive_id(mal) || !positive_id(episode)) return 0;
    int n = snprintf(out, cap, "https://api.aniskip.com/v2/skip-times/%s/%s"
                     "?types%%5B%%5D=op&types%%5B%%5D=ed&episodeLength=0", mal, episode);
    return n > 0 && (size_t)n < cap;
}

static double seconds(const jval *v)
{
    return js_type(v) == J_NUM ? js_num(v, -1) : -1;
}

void skip_parse(skip_track *out, const char *body)
{
    *out = (skip_track){0};
    if (!body || !*body) return;
    jdoc *doc = js_parse(body);
    const jval *results = js_find(doc, "results", NULL);
    if (js_true(js_find(doc, "found", NULL)) && js_type(results) == J_ARR) {
        for (const jslot *s = js_first(results); s; s = js_next(s)) {
            const jval *row = js_val(s), *v = js_get(row, "interval");
            const char *type = js_str(js_get(row, "skipType"));
            if (!type) continue;
            int i = !strcmp(type,"op") ? SKIP_OP : !strcmp(type,"ed") ? SKIP_ED : -1;
            if (i < 0 || out->range[i].length) continue;
            skip_range r = {seconds(js_get(v,"startTime")), seconds(js_get(v,"endTime")),
                            seconds(js_get(row,"episodeLength"))};
            if (r.start >= 0 && r.end > r.start && r.end - r.start <= 300 &&
                r.length > 0 && r.length <= 86400 && r.end <= r.length + 1)
                out->range[i] = r;
        }
    }
    js_free(doc);
    if (out->range[0].length && out->range[1].length &&
        out->range[0].end > out->range[1].start) *out = (skip_track){0};
}

/* A different cut can place the credits over dialogue. Never stretch a
 * crowd-sourced interval to fit a substantially different runtime. */
int skip_visible(const skip_track *track, int i, double duration)
{
    const skip_range *r = &track->range[i];
    return duration > 1 && r->length > 0 && fabs(r->length - duration) <= 6 &&
           r->start < duration - 1 && r->end <= duration + 2;
}

double skip_target(skip_track *track, double pos, double duration)
{
    for (int i = 0; i < SKIP_COUNT; i++) {
        const skip_range *r = &track->range[i];
        if ((track->used & (1u << i)) || !skip_visible(track,i,duration)) continue;
        double end = fmin(duration - 1, r->end);
        if (pos >= r->start && pos < end) {
            /* The decoder can land on an earlier keyframe inside this same
             * section. Also let someone rewind to watch it deliberately. */
            track->used |= 1u << i;
            return end - pos > 2 ? end : -1;
        }
    }
    return -1;
}
