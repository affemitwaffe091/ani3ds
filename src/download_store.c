#include "download.h"
#include "download_pack.h"
#include "quality.h"
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <inttypes.h>
#include <errno.h>
#include <unistd.h>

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



#ifdef __3DS__
#include <3ds.h>
/* An SD stat for every segment re-scans the FAT directory hundreds of
 * times. A directory batch already contains the file names and sizes. */
segment_info *download_segment_index(const char *dir, int first, int count)
{
    if (strncmp(dir,"sdmc:/",6)) return NULL;
    segment_info *map=calloc(count,sizeof *map);
    FS_DirectoryEntry *rows=malloc(32*sizeof *rows);
    FS_Archive sd;
    Handle handle;
    if (!map || !rows || R_FAILED(FSUSER_OpenArchive(&sd,ARCHIVE_SDMC,fsMakePath(PATH_EMPTY,""))))
        goto fail;
    Result rc=FSUSER_OpenDirectory(&handle,sd,fsMakePath(PATH_ASCII,dir+5));
    if (R_SUCCEEDED(rc)) {
        u32 n=0;
        do {
            rc=FSDIR_Read(handle,&n,32,rows);
            if (R_FAILED(rc)) break;
            for (u32 j=0;j<n;j++) {
                FS_DirectoryEntry *r=&rows[j];
                if ((r->attributes & FS_ATTRIBUTE_DIRECTORY) || !r->fileSize ||
                    r->fileSize>UINT32_MAX || r->name[5]!='.') continue;
                int id=0;
                for (int k=0;k<5;k++) {
                    if (r->name[k]<'0' || r->name[k]>'9') {id=-1;break;}
                    id=id*10+r->name[k]-'0';
                }
                id -= first;
                if (id<0 || id>=count) continue;
                char ext[4]={0};
                int k=0;
                while (k<3 && r->name[6+k] && r->name[6+k]<128) {
                    ext[k]=(char)r->name[6+k];k++;
                }
                if (r->name[6+k] || !k || (strcmp(ext,"ts") && strcmp(ext,"mp4") && strcmp(ext,"m4s") && strcmp(ext,"aac")))continue;
                if (map[id].size) {rc=-1;break;}
                map[id].size=(uint32_t)r->fileSize;
                memcpy(map[id].ext,ext,sizeof ext);
            }
        } while (n && R_SUCCEEDED(rc));
        FSDIR_Close(handle);
    }
    FSUSER_CloseArchive(sd);
    if (R_SUCCEEDED(rc)) {free(rows);return map;}
fail:
    free(rows);free(map);
    return NULL; /* Keep portable per-file verification as a fallback. */
}
#endif

static int read_entry(const char *key, download_entry *e, int verify)
{
    if (!valid_key(key)) return 0;
    memset(e, 0, sizeof *e);
    snprintf(e->key, sizeof e->key, "%s", key);
    char path[256], ver[16], line[64];
    download_path(e, "meta", path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = read_line(f, ver, sizeof ver) && (!strcmp(ver, "ANI3DS-DL1") || !strcmp(ver,"ANI3DS-DL2") || !strcmp(ver,"ANI3DS-DL3") || !strcmp(ver,"ANI3DS-DL4") || !strcmp(ver,"ANI3DS-DL5")) &&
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
        if (ok && strcmp(ver,"ANI3DS-DL1")) {
            int seg=0;
            ok=sscanf(line,"%d %llu %d",&e->height,&bytes,&seg)==3 && seg>0 && seg<=10000;
            e->segments=seg;
            e->grouped=!strcmp(ver,"ANI3DS-DL5")?2:!strcmp(ver,"ANI3DS-DL4");
        }
    }
    fclose(f);
    struct stat st;
    if (ok && e->segments) {
        char dir[160];
        download_path(e,"segments",dir,sizeof dir);
        /* Listing the library must not stat thousands of segments per show.
         * Verify the full file manifest immediately before opening a video. */
        if (!verify) {
            snprintf(path,sizeof path,"%s/index.m3u8",dir);
            return !stat(path,&st) && S_ISREG(st.st_mode) && st.st_size>0;
        }
        if(e->grouped==2){
            snprintf(path,sizeof path,"%s/index.m3u8",dir);
            return !stat(path,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&pack_complete(dir,e->segments,e->bytes);
        }
        uint64_t total=0;
        FILE *files=NULL;
        if(e->grouped || !strcmp(ver,"ANI3DS-DL3")){
            snprintf(path,sizeof path,"%s/files.txt",dir);
            files=fopen(path,"r");if(!files)return 0;
        }
        segment_info *index=NULL;
        char folder[176];
        int valid=1, group = e->grouped ? DOWNLOAD_GROUP : e->segments;
        for(int i=0;i<e->segments;i++){
            if (i % group == 0) {
                if (e->grouped) snprintf(folder,sizeof folder,"%s/g%03d",dir,i/group);
                else snprintf(folder,sizeof folder,"%s",dir);
#ifdef __3DS__
                free(index);
                int left=e->segments-i;
                index=download_segment_index(folder,i,left<group ? left : group);
#endif
            }
            unsigned long long bytes=0;
            char name[24],line[64],prefix[16];
            snprintf(prefix,sizeof prefix,"%05d.",i);
            if(files){
                if(!read_line(files,line,sizeof line)||sscanf(line,"%23s %llu",name,&bytes)!=2 ||
                   strncmp(name,prefix,6) ||
                   (strcmp(name+6,"ts")&&strcmp(name+6,"mp4")&&strcmp(name+6,"m4s")&&strcmp(name+6,"aac"))){
                    valid=0;break;
                }
            }else snprintf(name,sizeof name,"%05d.ts",i);
            uint64_t size;
            if(index) {
                if(strcmp(index[i % group].ext,name+6)){valid=0;break;}
                size=index[i % group].size;
            } else {
                snprintf(path,sizeof path,"%s/%s",folder,name);
                if(stat(path,&st)||st.st_size<=0||!S_ISREG(st.st_mode)){valid=0;break;}
                size=(uint64_t)st.st_size;
            }
            if(!size || (files && bytes!=size)){valid=0;break;}
            total+=size;
        }
        free(index);
        if(files){if(fgetc(files)!=EOF || ferror(files))valid=0;fclose(files);}
        if(!valid)return 0;
        snprintf(path,sizeof path,"%s/index.m3u8",dir);
        return total==e->bytes && !stat(path,&st) && st.st_size>0;
    }
    download_path(e, "mp4", path, sizeof path);
    return ok && !stat(path,&st) && (uint64_t)st.st_size == e->bytes;
}

int download_exists(const download_entry *e)
{
    download_entry tmp;
    return read_entry(e->key, &tmp, 1);
}

/* Never silently jump over a missing episode or change language. */
int download_next(const download_entry *saved, int n, int current)
{
    if (current < 0 || current >= n) return -1;
    const download_entry *a = &saved[current];
    if (!a->ep[0] || strspn(a->ep,"0123456789") != strlen(a->ep)) return -1;
    long ep = strtol(a->ep,NULL,10);
    if (ep < 0 || ep >= 1000000000) return -1;
    for (int i=0; i<n; i++) {
        const download_entry *b = &saved[i];
        if (strcmp(a->mode,b->mode) || strcmp(a->lang,b->lang)) continue;
        if (a->al[0] && b->al[0] ? strcmp(a->al,b->al) : strcmp(a->id,b->id)) continue;
        if (strspn(b->ep,"0123456789") == strlen(b->ep) && strtol(b->ep,NULL,10)==ep+1) return i;
    }
    return -1;
}

static int library_order(const void *pa,const void *pb)
{
    const download_entry *a=pa,*b=pb;
    int c=strcasecmp(a->title,b->title);
    if (!c) c=strcmp(a->mode,b->mode);
    if (!c) c=strcmp(a->lang,b->lang);
    if (c) return c;
    double x=strtod(a->ep,NULL),y=strtod(b->ep,NULL);
    if (!(x>=0)) x=0;
    if (!(y>=0)) y=0;
    return x<y ? -1 : x>y ? 1 : strcmp(a->key,b->key);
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
        if (read_entry(k,&out[n],0)) n++;
    }
    closedir(dir);
    if (n>1) qsort(out,n,sizeof *out,library_order);
    return n;
}

static void remove_resources(const char *dir, int root)
{
    char path[512];
    DIR *d=opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de=readdir(d))) {
        const char *n=de->d_name;
        size_t len=strlen(n);
        if (root && len == 4 && *n == 'g' && strspn(n+1,"0123456789") == 3 &&
            atoi(n+1) <= 9999 / DOWNLOAD_GROUP) {
            snprintf(path,sizeof path,"%s/%s",dir,n);
            struct stat st;
#ifdef __3DS__
            if (!stat(path,&st) && S_ISDIR(st.st_mode)) remove_resources(path,0);
#else
            if (!lstat(path,&st) && S_ISDIR(st.st_mode)) remove_resources(path,0);
#endif
            continue;
        }
        int resource=len>=8 && strspn(n,"0123456789")==5 &&
            (!strcmp(n+5,".tmp")||!strcmp(n+5,".ts")||!strcmp(n+5,".ts.part")||
             !strcmp(n+5,".mp4")||!strcmp(n+5,".mp4.part")||
             !strcmp(n+5,".m4s")||!strcmp(n+5,".m4s.part")||
             !strcmp(n+5,".aac")||!strcmp(n+5,".aac.part"));
        if (!strcmp(n,"index.m3u8") || !strcmp(n,"index.m3u8.part") ||
            !strcmp(n,"video.m3u8") || !strcmp(n,"video.m3u8.part") ||
            !strcmp(n,"audio.m3u8") || !strcmp(n,"audio.m3u8.part") ||
            !strcmp(n,"files.txt") || !strcmp(n,"files.txt.part") ||
            !strcmp(n,"pack.idx") || !strcmp(n,"video.ts") || !strcmp(n,"audio.ts") || !strcmp(n,"manifest") || !strcmp(n,"manifest.part") || !strcmp(n,"resume.bin") || !strcmp(n,"resume.tmp") || resource) {
            snprintf(path,sizeof path,"%s/%s",dir,n);
            remove(path);
        }
    }
    closedir(d); rmdir(dir);
}
void download_remove_cache(const download_entry *e)
{
    if (!valid_key(e->key)) return;
    char dir[160];
    download_path(e,"segments",dir,sizeof dir);
    remove_resources(dir,1);
}

int download_hls_path(const download_entry *e,char *out,size_t cap)
{
    return snprintf(out,cap,"%s/%s.segments/index.m3u8",DOWNLOAD_DIR,e->key)<(int)cap ? 0 : -1;
}

/* Store only bounded, parseable timing responses. A failed metadata lookup
 * never prevents the episode from downloading or playing. */
int download_save_times(const download_entry *e, const char *body)
{
    if (!body || !valid_key(e->key)) return -1;
    size_t n=strlen(body);
    if (!n || n>16384) return -1;
    skip_track track;
    skip_parse(&track,body);
    if (!track.range[SKIP_OP].length && !track.range[SKIP_ED].length) return -1;
    char tmp[160], path[160];
    download_path(e,"skip.part",tmp,sizeof tmp);
    download_path(e,"skip",path,sizeof path);
    FILE *f=fopen(tmp,"wb");
    if (!f) return -1;
    int ok=fwrite(body,1,n,f)==n;
    if (fclose(f)) ok=0;
    if (!ok || rename(tmp,path)) { remove(tmp); return -1; }
    return 0;
}

void download_read_times(const download_entry *e, skip_track *track)
{
    *track=(skip_track){0};
    if (!valid_key(e->key)) return;
    char path[160];
    download_path(e,"skip",path,sizeof path);
    FILE *f=fopen(path,"rb");
    if (!f) return;
    char *buf=malloc(16385);
    if (buf) {
        size_t n=fread(buf,1,16385,f);
        if (n && n<=16384 && !ferror(f)) { buf[n]=0; skip_parse(track,buf); }
        free(buf);
    }
    fclose(f);
}

int download_delete(const download_entry *e)
{
    if (!valid_key(e->key)) return -1;
    char path[160];
    download_path(e,"mp4",path,sizeof path);
    if (remove(path) && errno != ENOENT) return -1;
    download_remove_cache(e);
    download_path(e,"segments",path,sizeof path);
    struct stat remaining;
    if (!stat(path,&remaining) || errno!=ENOENT) return -1;
    const char *ext[]={"mp4.part","vtt","skip","skip.part","meta.part","meta"};
    for (unsigned i=0;i<sizeof ext/sizeof *ext;i++) {
        download_path(e,ext[i],path,sizeof path);
        if (remove(path) && errno!=ENOENT) return -1;
    }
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
    int ok = fprintf(f,"%s\n%s\n%s\n%s\n%s\n%s\n%s\n%d %llu %d\n",
                     safe.segments?(safe.grouped==2?"ANI3DS-DL5":safe.grouped?"ANI3DS-DL4":"ANI3DS-DL3"):"ANI3DS-DL1",
                     safe.id,safe.al,safe.title,safe.ep,safe.mode,safe.lang,
                     safe.height,(unsigned long long)safe.bytes,safe.segments) > 0;
    if (fflush(f) || ferror(f)) ok = 0;
    if (fclose(f)) ok = 0;
    if (!ok || rename(temp,path)) { remove(temp); return -1; }
    return 0;
}


/* Queue snapshots are written before replacing the previous snapshot. The
 * backup is recoverable if power is lost between the two FAT renames. */
static int queue_read(const char *path, download_pending *out,int max)
{
    FILE *f=fopen(path,"r");
    if (!f) return -1;
    char line[64]; int count=0;
    if (!read_line(f,line,sizeof line) || strcmp(line,"ANI3DS-Q1") ||
        !read_line(f,line,sizeof line) || sscanf(line,"%d",&count)!=1 ||
        count<0 || count>max) { fclose(f); return -1; }
    for (int i=0;i<count;i++) {
        download_pending *q=&out[i]; memset(q,0,sizeof *q);
        download_entry *e=&q->entry;
        if (!read_line(f,e->key,sizeof e->key) || !valid_key(e->key) ||
            !read_line(f,e->id,sizeof e->id) || !e->id[0] ||
            !read_line(f,e->al,sizeof e->al) || !read_line(f,e->title,sizeof e->title) ||
            !read_line(f,e->ep,sizeof e->ep) || !e->ep[0] ||
            !read_line(f,e->mode,sizeof e->mode) ||
            (strcmp(e->mode,"sub") && strcmp(e->mode,"dub")) ||
            !read_line(f,e->lang,sizeof e->lang) || !read_line(f,line,sizeof line) ||
            sscanf(line,"%d %d",&q->maxq,&q->failed)!=2 ||
            (q->maxq!=360 && q->maxq!=480 && q->maxq!=720) ||
            (q->failed!=0 && q->failed!=1)) { fclose(f); return -1; }
        q->maxq=quality_load(q->maxq);
        anime_t a={0}; download_entry check;
        snprintf(a.id,sizeof a.id,"%s",e->id); snprintf(a.al,sizeof a.al,"%s",e->al);
        download_entry_init(&check,&a,e->ep,e->mode,e->lang);
        if (strcmp(check.key,e->key)) { fclose(f); return -1; }
    }
    int ok=fgetc(f)==EOF && !ferror(f);
    fclose(f); return ok?count:-1;
}

int download_queue_load(download_pending *out,int max)
{
    int n=queue_read(DOWNLOAD_DIR "/queue.txt",out,max);
    if (n<0) n=queue_read(DOWNLOAD_DIR "/queue.bak",out,max);
    return n<0?0:n;
}

int download_queue_save(const download_pending *items,int n)
{
    if (n<0 || n>DOWNLOAD_MAX) return -1;
    mkdir(DOWNLOAD_DIR,0777);
    FILE *f=fopen(DOWNLOAD_DIR "/queue.tmp","w");
    if (!f) return -1;
    int ok=fprintf(f,"ANI3DS-Q1\n%d\n",n)>0;
    for (int i=0;i<n && ok;i++) {
        download_entry e=items[i].entry;
        clean_line(e.title); clean_line(e.id); clean_line(e.al); clean_line(e.ep); clean_line(e.lang);
        ok=fprintf(f,"%s\n%s\n%s\n%s\n%s\n%s\n%s\n%d %d\n",
            e.key,e.id,e.al,e.title,e.ep,e.mode,e.lang,items[i].maxq,items[i].failed)>0;
    }
    if (fflush(f) || ferror(f)) ok=0;
    if (fclose(f)) ok=0;
    if (!ok) { remove(DOWNLOAD_DIR "/queue.tmp"); return -1; }
    struct stat st;
    if (!stat(DOWNLOAD_DIR "/queue.txt",&st)) {
        remove(DOWNLOAD_DIR "/queue.bak");
        if (rename(DOWNLOAD_DIR "/queue.txt",DOWNLOAD_DIR "/queue.bak")) return -1;
    }
    if (rename(DOWNLOAD_DIR "/queue.tmp",DOWNLOAD_DIR "/queue.txt")) {
        rename(DOWNLOAD_DIR "/queue.bak",DOWNLOAD_DIR "/queue.txt"); return -1;
    }
    remove(DOWNLOAD_DIR "/queue.bak");
    return 0;
}
