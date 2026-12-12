#ifndef ANI3DS_UPDATE_H
#define ANI3DS_UPDATE_H

#include <string.h>

#define RELEASES_URL "https://github.com/affemitwaffe091/ani3ds/releases/"
#define RELEASE_VERSION_CAP 24

/* Accept only stable tags. Compare components numerically, including e.g.
 * 0.10.0 vs 0.9.9. Bound each component before multiplying. */
static inline int release_version(const char *s, unsigned v[3])
{
    if (!s) return 0;
    for (int i = 0; i < 3; ++i) {
        const char *start = s;
        unsigned n = 0;
        while (*s >= '0' && *s <= '9') {
            if (s - start >= 6) return 0;
            n = n * 10 + (*s++ - '0');
        }
        if (s == start || (*start == '0' && s - start > 1)) return 0;
        v[i] = n;
        if (i < 2 && *s++ != '.') return 0;
    }
    return *s == 0;
}

/* Return a pointer into the redirect URL, never arbitrary header text. */
static inline const char *release_newer(const char *installed, long status, const char *url)
{
    static const char prefix[] = RELEASES_URL "tag/";
    if ((status != 302 && status != 301 && status != 307 && status != 308) ||
        !url || strncmp(url, prefix, sizeof prefix - 1)) return NULL;
    const char *tag = url + sizeof prefix - 1;
    if (*tag == 'v') ++tag;
    unsigned local[3], remote[3];
    if (!release_version(installed, local) || !release_version(tag, remote)) return NULL;
    for (int i = 0; i < 3; ++i)
        if (remote[i] != local[i]) return remote[i] > local[i] ? tag : NULL;
    return NULL;
}
#endif
