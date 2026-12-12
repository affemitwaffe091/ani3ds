#ifndef ANI3DS_DOWNLOAD_H
#define ANI3DS_DOWNLOAD_H
#include "scrape.h"
#include <stdint.h>
#ifndef DOWNLOAD_DIR
#define DOWNLOAD_DIR "sdmc:/3ds/ani3ds/downloads"
#endif
#define DOWNLOAD_MAX 256
typedef struct {
    char key[17], id[96], al[16], title[200], ep[16], mode[8], lang[32];
    int height;
    uint64_t bytes;
} download_entry;
typedef struct {
    download_entry entry;
    int maxq;
    int cancel, done, percent, phase, result, sub_missing;
    char error[160];
} download_job;
void download_entry_init(download_entry *e, const anime_t *a, const char *ep,
                         const char *mode, const char *lang);
void download_path(const download_entry *e, const char *ext, char *out, size_t cap);
int download_exists(const download_entry *e);
int download_list(download_entry *out, int max);
int download_publish(const download_entry *e);
int download_delete(const download_entry *e);
void download_run(void *arg);
int play_download(const download_entry *e, char *msg, size_t msglen);
#endif
