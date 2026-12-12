#ifndef NET_H
#define NET_H
#include <stddef.h>
#include <curl/curl.h>
int net_check_update(const char *installed, volatile int *cancel, char *out, size_t cap);
char *net_skip_get(const char *url, long *status);
char *net_image_get(CURL *worker, const char *url, long *status, size_t *len, char *err, size_t errlen);

/* one-time setup; ca_bundle may be NULL on Linux (system store) */
int net_init(const char *ca_bundle);
void net_exit(void);

/* GET url completely; referer may be NULL. returns malloc'd NUL-terminated body
 * (also on HTTP errors, check *status), NULL on transport failure (err filled). */
char *net_get(const char *url, const char *referer, long *status, size_t *len, char *err, size_t errlen);
/* same, with an Origin header (may be NULL) */
char *net_get2(const char *url, const char *referer, const char *origin, long *status, size_t *len, char *err, size_t errlen);
char *net_get2_final(const char *url, const char *referer, const char *origin,
                     long *status, size_t *len, char *err, size_t errlen,
                     long timeout_ms, char *final_url, size_t final_cap);
/* A caller-owned easy handle stays exclusive to its worker and can reuse connections. */
char *net_get2_final_on(CURL *worker, const char *url, const char *referer, const char *origin,
                        long *status, size_t *len, char *err, size_t errlen,
                        long timeout_ms, char *final_url, size_t final_cap);

/* log sink, set by the app */
extern void (*net_log)(const char *fmt, ...);
#endif
