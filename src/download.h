#ifndef ANI3DS_DOWNLOAD_H
#define ANI3DS_DOWNLOAD_H
#include "scrape.h"
#include "aniskip.h"
#include <stdint.h>
#ifndef DOWNLOAD_DIR
#define DOWNLOAD_DIR "sdmc:/3ds/ani3ds/downloads"
#endif
#define DOWNLOAD_MAX 256
/* Fixed on-disk layout for DL4. Older saved and partial episodes stay flat. */
#define DOWNLOAD_GROUP 32
typedef struct {
    char key[17], id[96], al[16], title[200], ep[16], mode[8], lang[32];
    int height;
    int segments, grouped; /* 0 flat, 1 grouped, 2 packed TS (DL5) */
    uint64_t bytes;
} download_entry;
typedef struct {
    download_entry entry;
    int maxq, parallel, eco;
    unsigned bytes_live; /* atomic, capped by 2 GiB limit */
    int cancel, done, percent, phase, result, sub_missing;
    char error[160];
    int retry_sd, rate_limited, retry_after;
    int retry_seconds; /* atomic countdown, zero outside recovery */
} download_job;
void download_entry_init(download_entry *e, const anime_t *a, const char *ep,
                         const char *mode, const char *lang);
void download_path(const download_entry *e, const char *ext, char *out, size_t cap);
int download_next(const download_entry *saved, int n, int current);
int download_save_times(const download_entry *e, const char *body);
void download_read_times(const download_entry *e, skip_track *track);
int download_exists(const download_entry *e);
int download_list(download_entry *out, int max);
int download_publish(const download_entry *e);
int download_delete(const download_entry *e);
typedef struct { download_entry entry; int maxq, failed; } download_pending;
int download_queue_load(download_pending *out, int max);
int download_queue_save(const download_pending *items, int n);
typedef struct { uint32_t size; char ext[4]; } segment_info;
#ifdef __3DS__
segment_info *download_segment_index(const char *dir,int first,int count);
#endif
void download_remove_cache(const download_entry *e);
int download_hls_path(const download_entry *e, char *out, size_t cap);
int download_hls(download_job *j, const source_t *s);
void download_run(void *arg);
int play_download(const download_entry *e, int has_next, char *msg, size_t msglen);
#endif
