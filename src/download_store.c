#include "download.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <inttypes.h>
#include <errno.h>

static uint64_t hash_field(uint64_t h, const char *s)
{
    while (*s) { h ^= (unsigned char)*s++; h *= UINT64_C(1099511628211); }
    return (h ^ 255) * UINT64_C(1099511628211);
}

void download_entry_init(download_entry *e, const anime_t *a, const char *ep,
                         const char *mode, const char *lang)
{
    memset(e, 0, sizeof *e);
    snprintf(e->id, sizeof e->id, "%s", a->id);
    snprintf(e->al, sizeof e->al, "%s", a->al);
    snprintf(e->title, sizeof e->title, "%s", a->title);
    snprintf(e->ep, sizeof e->ep, "%s", ep);
    snprintf(e->mode, sizeof e->mode, "%s", mode);
    snprintf(e->lang, sizeof e->lang, "%s", !strcmp(mode,"dub") ? "" : lang);
    uint64_t h = hash_field(UINT64_C(14695981039346656037), e->al[0] ? "al" : "mi");
    h = hash_field(h, e->al[0] ? e->al : e->id);
    h = hash_field(h, e->ep);
    h = hash_field(h, e->mode);
    h = hash_field(h, e->lang);
    snprintf(e->key, sizeof e->key, "%016" PRIx64, h);
}

static int valid_key(const char *k)
{
    return strlen(k) == 16 && strspn(k, "0123456789abcdef") == 16;
}

void download_path(const download_entry *e, const char *ext, char *out, size_t cap)
{
    snprintf(out, cap, "%s/%s.%s", DOWNLOAD_DIR, e->key, ext);
}

static void clean_line(char *s)
{
    for (; *s; ++s) if ((unsigned char)*s < 32) *s = ' ';
}

static int read_line(FILE *f, char *s, size_t cap)
{
    size_t n=0;
    int c;
    while ((c=fgetc(f))!=EOF && c!='\n') {
        if (c=='\r') continue;
        if (n+1>=cap || !c) return 0;
        s[n++]=(char)c;
    }
    s[n]=0;
    return c=='\n';
}

static int read_entry(const char *key, download_entry *e)
{
    if (!valid_key(key)) return 0;
    memset(e, 0, sizeof *e);
    snprintf(e->key, sizeof e->key, "%s", key);
    char path[160], ver[16], line[64];
    download_path(e, "meta", path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = read_line(f, ver, sizeof ver) && !strcmp(ver, "ANI3DS-DL1") &&
        read_line(f,e->id,sizeof e->id) && read_line(f,e->al,sizeof e->al) &&
        read_line(f,e->title,sizeof e->title) && read_line(f,e->ep,sizeof e->ep) &&
        read_line(f,e->mode,sizeof e->mode) && read_line(f,e->lang,sizeof e->lang) &&
        read_line(f,line,sizeof line);
    if (ok) {
        unsigned long long bytes = 0;
        ok = sscanf(line,"%d %llu",&e->height,&bytes) == 2 &&
             e->height > 0 && e->height <= 720 && bytes > 0 &&
             (!strcmp(e->mode,"sub") || !strcmp(e->mode,"dub"));
        e->bytes = bytes;
    }
    fclose(f);
    download_path(e, "mp4", path, sizeof path);
    struct stat st;
    return ok && !stat(path,&st) && (uint64_t)st.st_size == e->bytes;
}

int download_exists(const download_entry *e)
{
    download_entry tmp;
    return read_entry(e->key, &tmp);
}

int download_list(download_entry *out, int max)
{
    DIR *dir = opendir(DOWNLOAD_DIR);
    if (!dir) return 0;
    int n = 0;
    struct dirent *d;
    while (n < max && (d = readdir(dir))) {
        if (strlen(d->d_name) != 21 || strcmp(d->d_name+16,".meta")) continue;
        char k[17]; memcpy(k,d->d_name,16); k[16]=0;
        if (read_entry(k,&out[n])) n++;
    }
    closedir(dir);
    return n;
}

int download_delete(const download_entry *e)
{
    if (!valid_key(e->key)) return -1;
    char path[160];
    download_path(e,"mp4",path,sizeof path);
    if (remove(path) && errno != ENOENT) return -1;
    download_path(e,"vtt",path,sizeof path); remove(path);
    download_path(e,"meta",path,sizeof path); remove(path);
    return 0;
}

int download_publish(const download_entry *e)
{
    char path[160], temp[160];
    download_path(e,"meta",path,sizeof path);
    download_path(e,"meta.part",temp,sizeof temp);
    FILE *f = fopen(temp,"w");
    if (!f) return -1;
    download_entry safe = *e;
    clean_line(safe.title); clean_line(safe.id); clean_line(safe.al);
    clean_line(safe.ep); clean_line(safe.lang);
    int ok = fprintf(f,"ANI3DS-DL1\n%s\n%s\n%s\n%s\n%s\n%s\n%d %llu\n",
                     safe.id,safe.al,safe.title,safe.ep,safe.mode,safe.lang,
                     safe.height,(unsigned long long)safe.bytes) > 0;
    if (fflush(f) || ferror(f)) ok = 0;
    if (fclose(f)) ok = 0;
    if (!ok || rename(temp,path)) { remove(temp); return -1; }
    return 0;
}

