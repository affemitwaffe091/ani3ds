/* Resumable, bounded parallel downloads for finite, unencrypted HLS.
 * Supports muxed or split audio/video, TS, ADTS and whole fMP4 resources.
 * Other playlists keep using the existing lossless MP4 remux path.
 * Only completed, HTTP-verified segments are reused, and only if the
 * entire resolved playlist identity matches. No remote URLs are stored. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <errno.h>
#include <sys/socket.h>
#include <mbedtls/sha256.h>
#include "download.h"
#include "download_index.h"
#include "download_pack.h"
#include "app.h"
#include "net.h"
#include "vp.h"

#define MAX_SEGMENTS 10000
#define FILE_CAP (64u*1024*1024)
#define TOTAL_CAP 0x7f000000u
#define UNSUPPORTED (-3)

extern void pb_curl_prepare(void *);
enum { MEDIA_TS, MEDIA_INIT, MEDIA_M4S, MEDIA_AAC };
typedef struct { char **urls; unsigned char *kind; int n, cap, grouped; char *local; size_t len, alloc; } plan_t;
static const char *extension(int k){return k==MEDIA_INIT?"mp4":k==MEDIA_M4S?"m4s":k==MEDIA_AAC?"aac":"ts";}
static void resource_path(const plan_t *p,const char *dir,int i,char *out,size_t cap){
    if (p->grouped==1) snprintf(out,cap,"%s/g%03d/%05d.%s",dir,i/DOWNLOAD_GROUP,i,extension(p->kind[i]));
    else snprintf(out,cap,"%s/%05d.%s",dir,i,extension(p->kind[i]));
}
#define PACK_MEMORY (2u*1024*1024)
#define PIPE_CAP 11
typedef struct { char *buffer; FILE *spill; int id; unsigned size; } write_item;
typedef struct {
    download_job *job; const source_t *source; plan_t *plan;
    char dir[160]; LightLock lock;
    uint32_t *sizes; /* each worker owns its assigned slot until join */
    int next, done, failed, unsupported; char error[128];
    download_pack pack;
    LightLock submit_lock;
    LightEvent writer_ready,writer_done;
    Thread writer;
    int writer_stop,writer_result,writer_id;
    const void *writer_data;
    FILE *writer_spill;
    unsigned writer_size;
    /* Two spare buffers let completed transfers hand off ownership without
     * waiting for SD. The semaphore bounds memory even under SD stalls. */
    int pipelined,buffer_count,free_count,qhead,qcount;
    char *buffers[PIPE_CAP],*available[PIPE_CAP];
    write_item pending[PIPE_CAP];
    LightSemaphore free_buffers,ready_items;
    LightLock pipe_lock;
    unsigned wait_ms,write_ms;
} pool_t;
static int cancelled(download_job *j) { return __atomic_load_n(&j->cancel,__ATOMIC_ACQUIRE); }
static int http_url(const char *s) { return s && (!strncmp(s,"https://",8)||!strncmp(s,"http://",7)); }
static char *join_url(const char *base,const char *rel)
{
    CURLU *u=curl_url();char *v=NULL,*r=NULL;
    if(u && !curl_url_set(u,CURLUPART_URL,base,0) &&
       !curl_url_set(u,CURLUPART_URL,rel,0) &&
       !curl_url_get(u,CURLUPART_URL,&v,0) && http_url(v)) r=strdup(v);
    curl_free(v);curl_url_cleanup(u);return r;
}
static void free_plan(plan_t *p)
{
    for(int i=0;i<p->n;i++)free(p->urls[i]);
    free(p->urls);free(p->kind);free(p->local);memset(p,0,sizeof *p);
}
static int append(plan_t *p,const char *s)
{
    size_t n=strlen(s);
    if(p->len+n+2>4*1024*1024)return -1;
    if(p->len+n+2>p->alloc){
        size_t cap=p->alloc?p->alloc:4096;
        while(cap<p->len+n+2)cap*=2;
        char *v=realloc(p->local,cap);if(!v)return -1;
        p->local=v;p->alloc=cap;
    }
    memcpy(p->local+p->len,s,n);p->len+=n;p->local[p->len++]='\n';p->local[p->len]=0;
    return 0;
}
static int add_resource(plan_t *p,const char *base,const char *uri,const char *dir,int kind,char *path,size_t cap)
{
    if(p->n>=MAX_SEGMENTS)return -1;
    if(p->n==p->cap){
        int n=p->cap?p->cap*2:128;
        char **v=realloc(p->urls,n*sizeof *v);if(!v)return -1;p->urls=v;
        unsigned char *k=realloc(p->kind,n);if(!k)return -1;p->kind=k;p->cap=n;
    }
    char *u=join_url(base,uri);if(!u)return -1;
    p->urls[p->n]=u;p->kind[p->n]=(unsigned char)kind;
    resource_path(p,dir,p->n++,path,cap);
    return 0;
}
static int parse_plan(plan_t *p,const char *base,char *text,const char *dir,int audio)
{
    int first=1,pending=0,end=0,fragmented=0,start=p->n;
    char *save=NULL;
    for(char *l=strtok_r(text,"\n",&save);l;l=strtok_r(NULL,"\n",&save)){
        l[strcspn(l,"\r")]=0;
        if(!*l)continue;
        if(first){if(strcmp(l,"#EXTM3U"))return -1;first=0;}
        if(end)return -1;
        if(l[0]=='#'){
            if(!strncmp(l,"#EXT-X-MAP:",11)){
                /* fMP4 init segments, with no byte range or external keys. */
                const char *u=l+11;
                if(strncmp(u,"URI=\"",5))return -1;
                u+=5;const char *q=strchr(u,'"');
                if(!q||q[1]||q==u||q-u>2047)return -1;
                char uri[2048],path[192],tag[256];memcpy(uri,u,q-u);uri[q-u]=0;
                if(add_resource(p,base,uri,dir,MEDIA_INIT,path,sizeof path))return -1;
                snprintf(tag,sizeof tag,"#EXT-X-MAP:URI=\"file:%s\"",path);
                if(append(p,tag))return -1;
                fragmented=1;continue;
            }
            if(!strncmp(l,"#EXTINF:",8)){
                if(pending)return -1;
                pending=1;
            }else if(!strcmp(l,"#EXT-X-ENDLIST")){
                if(pending)return -1;
                end=1;
            }else if(!strcmp(l,"#EXTM3U") ||
                     !strncmp(l,"#EXT-X-VERSION:",15) ||
                     !strncmp(l,"#EXT-X-TARGETDURATION:",22) ||
                     !strncmp(l,"#EXT-X-MEDIA-SEQUENCE:",22) ||
                     !strncmp(l,"#EXT-X-DISCONTINUITY-SEQUENCE:",30) ||
                     !strncmp(l,"#EXT-X-PLAYLIST-TYPE:",21) ||
                     !strcmp(l,"#EXT-X-DISCONTINUITY") ||
                     !strcmp(l,"#EXT-X-INDEPENDENT-SEGMENTS") || !strcmp(l,"#EXT-X-KEY:METHOD=NONE")) {
            }else if(!strncmp(l,"#EXT-X-PROGRAM-DATE-TIME:",25) || strncmp(l,"#EXT",4)){
                continue;
            }else {app_log("download: unsupported HLS tag %.*s",(int)(strcspn(l,":")>48?48:strcspn(l,":")),l);return -1;}
            if(append(p,l))return -1;
        }else{
            if(!pending)return -1;
            size_t endurl=strcspn(l,"?#");
            int kind=fragmented?MEDIA_M4S:audio&&endurl>=4&&!strncmp(l+endurl-4,".aac",4)?MEDIA_AAC:MEDIA_TS;
            char path[192],line[224];
            if(add_resource(p,base,l,dir,kind,path,sizeof path))return -1;
            snprintf(line,sizeof line,"file:%s",path);
            if(append(p,line))return -1;
            pending=0;
        }
    }
    return !first && end && !pending && p->n>start?0:-1;
}
static int write_atomic(const char *path,const char *text)
{
    char temp[256];snprintf(temp,sizeof temp,"%s.part",path);
    FILE *f=fopen(temp,"wb");if(!f)return -1;
    int ok=fputs(text,f)>=0;
    if(fflush(f)||ferror(f))ok=0;
    if(fclose(f))ok=0;
    if(ok){remove(path);if(!rename(temp,path))return 0;}
    remove(temp);return -1;
}
/* Validate the same media header while receiving data, instead of
 * flushing and seeking back to read it from the SD card after each file. */
static int valid_header(const unsigned char *b,size_t n,unsigned size,int kind)
{
    if(n<8||size<8||size>FILE_CAP)return 0;
    if(kind==MEDIA_TS)return n>=189&&b[0]==0x47&&b[188]==0x47&&!(size%188);
    if(kind==MEDIA_AAC)return (b[0]==0xff&&(b[1]&0xf6)==0xf0)||!memcmp(b,"ID3",3);
    uint32_t boxsize=(uint32_t)b[0]<<24|(uint32_t)b[1]<<16|(uint32_t)b[2]<<8|b[3];
    int box=kind==MEDIA_INIT?(!memcmp(b+4,"ftyp",4)||!memcmp(b+4,"moov",4)):
        (!memcmp(b+4,"styp",4)||!memcmp(b+4,"moof",4)||!memcmp(b+4,"sidx",4)||!memcmp(b+4,"emsg",4));
    return box&&(boxsize==1||(boxsize>=8&&boxsize<=size));
}
static unsigned segment_size(const char *path,int kind)
{
    FILE *f=fopen(path,"rb");if(!f)return 0;
    struct stat st;unsigned size=0;
    if(!fstat(fileno(f),&st)&&st.st_size>=8&&st.st_size<=FILE_CAP){
        unsigned char header[189];size_t n=fread(header,1,sizeof header,f);
        if(valid_header(header,n,(unsigned)st.st_size,kind))size=(unsigned)st.st_size;
    }
    fclose(f);return size;
}
static int resume_scan(pool_t *p,const char *digest)
{
    char path[192],folder[192];
    uint32_t *hints=calloc(p->plan->n,sizeof *hints);
    snprintf(path,sizeof path,"%s/resume.bin",p->dir);
    FILE *f=hints?fopen(path,"rb"):NULL;
    if(f){dl_index_read(f,digest,hints,p->plan->n);fclose(f);}
    int indexed=0,checked=0,group=p->plan->grouped?DOWNLOAD_GROUP:p->plan->n;
    u64 t=osGetTime();
    for(int first=0;first<p->plan->n&&!cancelled(p->job);first+=group){
        int n=p->plan->n-first;if(n>group)n=group;
        if(p->plan->grouped)snprintf(folder,sizeof folder,"%s/g%03d",p->dir,first/group);
        else snprintf(folder,sizeof folder,"%s",p->dir);
        segment_info *map=download_segment_index(folder,first,n);
        for(int k=0;k<n&&!cancelled(p->job);k++){
            int i=first+k;unsigned size=0;
            if(map&&(!map[k].size||strcmp(map[k].ext,extension(p->plan->kind[i]))))continue;
            if(map&&hints&&hints[i]&&map[k].size==hints[i]&&hints[i]<=FILE_CAP){
                size=hints[i];indexed++;
            }else{
                resource_path(p->plan,p->dir,i,path,sizeof path);
                size=segment_size(path,p->plan->kind[i]);checked++;
                if(!size&&map&&map[k].size)remove(path);
            }
            p->sizes[i]=size;
        }
        free(map);
    }
    free(hints);
    app_log("download: resume index %d hits, %d file checks in %lums",indexed,checked,(unsigned long)(osGetTime()-t));
    return cancelled(p->job)?-1:0;
}
static void save_resume(pool_t *p,const char *digest)
{
    char path[192],temp[192];snprintf(path,sizeof path,"%s/resume.bin",p->dir);
    snprintf(temp,sizeof temp,"%s/resume.tmp",p->dir);
    FILE *f=fopen(temp,"wb");if(!f)return;
    int ok=!dl_index_write(f,digest,p->sizes,p->plan->n);
    if(fflush(f)||ferror(f))ok=0;
    if(fclose(f))ok=0;
    if(ok){remove(path);if(!rename(temp,path))return;}
    remove(temp);
}
static int socket_tune(void *arg,curl_socket_t fd,curlsocktype purpose)
{
    (void)arg;
    if(purpose==CURLSOCKTYPE_IPCXN){
        int n=48*1024;
        if(setsockopt(fd,SOL_SOCKET,SO_RCVBUF,&n,sizeof n)){n=32*1024;setsockopt(fd,SOL_SOCKET,SO_RCVBUF,&n,sizeof n);}
        n=32*1024;setsockopt(fd,SOL_SOCKET,SO_SNDBUF,&n,sizeof n);
    }
    return CURL_SOCKOPT_OK;
}
typedef struct {
    pool_t *p; FILE *f; unsigned bytes;
    unsigned char header[189],*memory;
    char spill[192];
} sink_t;
static void buffer_return(pool_t *p,char *b)
{
    if(!b)return;
    LightLock_Lock(&p->pipe_lock);
    p->available[p->free_count++]=b;
    LightLock_Unlock(&p->pipe_lock);
    LightSemaphore_Release(&p->free_buffers,1);
}
static char *buffer_take(pool_t *p)
{
    u64 t=osGetTime();
    LightSemaphore_Acquire(&p->free_buffers,1);
    __atomic_fetch_add(&p->wait_ms,(unsigned)(osGetTime()-t),__ATOMIC_RELAXED);
    LightLock_Lock(&p->pipe_lock);
    char *b=p->available[--p->free_count];
    LightLock_Unlock(&p->pipe_lock);
    return b;
}
static void pipe_free(pool_t *p)
{
    for(int i=0;i<p->buffer_count;i++)free(p->buffers[i]);
    p->buffer_count=p->free_count=0;
}
static void pipe_init(pool_t *p,int workers)
{
    p->pipelined=0;
    for(int i=0;i<workers+2;i++){
        char *b=malloc(PACK_MEMORY);
        if(!b){pipe_free(p);return;}
        p->buffers[p->buffer_count++]=b;
        p->available[p->free_count++]=b;
    }
    LightLock_Init(&p->pipe_lock);
    LightSemaphore_Init(&p->free_buffers,p->free_count,PIPE_CAP);
    LightSemaphore_Init(&p->ready_items,0,PIPE_CAP+1);
    p->qhead=p->qcount=0;p->pipelined=1;
}
static void pipe_submit(pool_t *p,int idx,sink_t *s,char **buffer)
{
    LightLock_Lock(&p->pipe_lock);
    int slot=(p->qhead+p->qcount)%PIPE_CAP;
    p->pending[slot]=(write_item){*buffer,s->f,idx,s->bytes};
    ++p->qcount;
    *buffer=NULL;s->f=NULL; /* ownership transferred to writer */
    LightLock_Unlock(&p->pipe_lock);
    LightSemaphore_Release(&p->ready_items,1);
}
static void pipeline_writer(pool_t *p)
{
    for(;;){
        LightSemaphore_Acquire(&p->ready_items,1);
        LightLock_Lock(&p->pipe_lock);
        if(!p->qcount){
            int stop=p->writer_stop;
            LightLock_Unlock(&p->pipe_lock);
            if(stop)break;
            continue;
        }
        write_item item=p->pending[p->qhead];
        p->qhead=(p->qhead+1)%PIPE_CAP;--p->qcount;
        LightLock_Unlock(&p->pipe_lock);
        u64 t=osGetTime();
        int rc=pack_append(&p->pack,item.id,item.buffer,item.spill,item.size);
        p->write_ms+=(unsigned)(osGetTime()-t);
        if(item.spill){
            char path[192];snprintf(path,sizeof path,"%s/%05d.tmp",p->dir,item.id);
            fclose(item.spill);remove(path);
        }
        LightLock_Lock(&p->lock);
        if(!rc){
            p->sizes[item.id]=item.size;
            ++p->done;
            __atomic_store_n(&p->job->percent,p->done*100/p->plan->n,__ATOMIC_RELEASE);
        }else{
            __atomic_fetch_sub(&p->job->bytes_live,item.size,__ATOMIC_RELAXED);
            if(!__atomic_load_n(&p->failed,__ATOMIC_ACQUIRE))snprintf(p->error,sizeof p->error,"Packed SD write failed");
            __atomic_store_n(&p->failed,1,__ATOMIC_RELEASE);
        }
        LightLock_Unlock(&p->lock);
        buffer_return(p,item.buffer);
    }
}
static void packed_writer(void *arg)
{
    pool_t *p=arg;
    if(p->pipelined){pipeline_writer(p);return;}
    for(;;){
        LightEvent_Wait(&p->writer_ready);
        if(p->writer_stop)break;
        u64 t=osGetTime();
        p->writer_result=pack_append(&p->pack,p->writer_id,p->writer_data,p->writer_spill,p->writer_size);
        p->write_ms+=(unsigned)(osGetTime()-t);
        LightEvent_Signal(&p->writer_done);
    }
}
static int submit_pack(pool_t *p,int idx,sink_t *s)
{
    u64 t=osGetTime();
    LightLock_Lock(&p->submit_lock);
    p->writer_id=idx;p->writer_data=s->memory;p->writer_spill=s->f;p->writer_size=s->bytes;
    LightEvent_Signal(&p->writer_ready);
    LightEvent_Wait(&p->writer_done);
    int rc=p->writer_result;
    LightLock_Unlock(&p->submit_lock);
    __atomic_fetch_add(&p->wait_ms,(unsigned)(osGetTime()-t),__ATOMIC_RELAXED);
    return rc;
}
static int stopped(pool_t *p){return cancelled(p->job)||__atomic_load_n(&p->failed,__ATOMIC_ACQUIRE);}
static size_t sink(char *data,size_t sz,size_t count,void *arg)
{
    sink_t *s=arg;size_t n=sz*count;
    if(stopped(s->p)||n>FILE_CAP-s->bytes)return 0;
    unsigned *live=&s->p->job->bytes_live;
    unsigned old=__atomic_load_n(live,__ATOMIC_RELAXED);
    do {if(n>TOTAL_CAP-old)return 0;}
    while(!__atomic_compare_exchange_n(live,&old,old+(unsigned)n,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED));
    int ok=1;
    if(s->p->plan->grouped==2&&!s->f){
        if(s->memory&&s->bytes+n<=PACK_MEMORY)memcpy(s->memory+s->bytes,data,n);
        else{
            s->f=fopen(s->spill,"w+b");
            ok=s->f&&(!s->bytes||fwrite(s->memory,1,s->bytes,s->f)==s->bytes)&&fwrite(data,1,n,s->f)==n;
        }
    }else ok=fwrite(data,1,n,s->f)==n;
    if(!ok){__atomic_fetch_sub(live,(unsigned)n,__ATOMIC_RELAXED);return 0;}
    if(s->bytes<sizeof s->header){
        size_t k=sizeof s->header-s->bytes;if(k>n)k=n;
        memcpy(s->header+s->bytes,data,k);
    }
    s->bytes+=(unsigned)n;return n;
}
static int xfer(void *arg,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d)
{(void)a;(void)b;(void)c;(void)d;return stopped(arg);}
static int fetch(pool_t *p,CURL *curl,int idx,char **owned)
{
    char *buffer=*owned;
    char path[192],part[208];
    resource_path(p->plan,p->dir,idx,path,sizeof path);
    /* A short 8.3 temporary name avoids a long-name directory entry. */
    snprintf(part,sizeof part,"%s",path);
    strcpy(strrchr(part,'.'),".tmp");
    for(int tr=0;tr<3&&!stopped(p);tr++){
        int packed=p->plan->grouped==2;
        FILE *f=packed?NULL:fopen(part,"wb");if(!packed&&!f)return -1;
        if(f&&buffer)setvbuf(f,buffer,_IOFBF,128*1024);
        sink_t s={.p=p,.f=f,.memory=packed?(unsigned char*)buffer:NULL};
        if(packed)snprintf(s.spill,sizeof s.spill,"%s/%05d.tmp",p->dir,idx);
        curl_easy_reset(curl);pb_curl_prepare(curl);
        curl_easy_setopt(curl,CURLOPT_URL,p->plan->urls[idx]);
        curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"http,https");
        curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS_STR,"http,https");
        curl_easy_setopt(curl,CURLOPT_REFERER,p->source->referer);
        curl_easy_setopt(curl,CURLOPT_FAILONERROR,1L);
        curl_easy_setopt(curl,CURLOPT_TIMEOUT,60L);
        curl_easy_setopt(curl,CURLOPT_SOCKOPTFUNCTION,socket_tune);
        curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,sink);
        curl_easy_setopt(curl,CURLOPT_WRITEDATA,&s);
        curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
        curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,xfer);
        curl_easy_setopt(curl,CURLOPT_XFERINFODATA,p);
        struct curl_slist *headers=NULL;char origin[180];
        if(p->source->origin[0]){
            snprintf(origin,sizeof origin,"Origin: %s",p->source->origin);
            headers=curl_slist_append(headers,origin);
            curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
        }
        CURLcode rc=curl_easy_perform(curl);
        long status=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
        curl_off_t expected=-1;curl_easy_getinfo(curl,CURLINFO_CONTENT_LENGTH_DOWNLOAD_T,&expected);
        curl_easy_reset(curl);curl_slist_free_all(headers);
        f=s.f;
        int ok=!f||(!fflush(f)&&!ferror(f));
        int good=rc==CURLE_OK&&status==200&&ok&&!stopped(p)&&s.bytes&&(expected<0||expected==s.bytes);
        int invalid=good&&!valid_header(s.header,s.bytes<sizeof s.header?s.bytes:sizeof s.header,s.bytes,p->plan->kind[idx]);
        struct stat st;
        if(good&&f&&(fstat(fileno(f),&st)||st.st_size!=s.bytes))good=0;
        if(packed){
            int attempted=good&&!invalid&&!stopped(p);
            if(attempted&&p->pipelined){pipe_submit(p,idx,&s,owned);return 0;}
            int committed=attempted&&!submit_pack(p,idx,&s);
            if(f){fclose(f);remove(s.spill);}
            if(committed){p->sizes[idx]=s.bytes;return 0;}
            if(attempted){__atomic_fetch_sub(&p->job->bytes_live,s.bytes,__ATOMIC_RELAXED);return -1;}
        }else{
            if(fclose(f))good=0;
            if(good&&!invalid&&!stopped(p)&&!rename(part,path)){p->sizes[idx]=s.bytes;return 0;}
            remove(part);
        }
        __atomic_fetch_sub(&p->job->bytes_live,s.bytes,__ATOMIC_RELAXED);

        if(stopped(p))return -2;
        if(invalid)return UNSUPPORTED;
        if(status==401||status==403||status==404)break;
        svcSleepThread(300000000LL);
    }
    return stopped(p)?-2:-1;
}
static void fetch_worker(void *arg)
{
    pool_t *p=arg;
    CURL *c=curl_easy_init();
    if(!c){__atomic_store_n(&p->failed,1,__ATOMIC_RELEASE);return;}
    char *buffer=p->pipelined?NULL:malloc(p->plan->grouped==2?PACK_MEMORY:128*1024);
    while(!stopped(p)){
        LightLock_Lock(&p->lock);
        int i=p->next++;
        LightLock_Unlock(&p->lock);
        if(i>=p->plan->n)break;
        if(p->sizes[i])continue;
        if(p->pipelined&&!buffer)buffer=buffer_take(p);
        if(stopped(p))break;
        int r=fetch(p,c,i,&buffer);
        if(r){
            if(r!=-2){LightLock_Lock(&p->lock);if(r==UNSUPPORTED)p->unsupported=1;snprintf(p->error,sizeof p->error,"Segment %d failed",i+1);__atomic_store_n(&p->failed,1,__ATOMIC_RELEASE);LightLock_Unlock(&p->lock);}
            break;
        }
        if(p->pipelined)continue;
        LightLock_Lock(&p->lock);
        ++p->done;
        __atomic_store_n(&p->job->percent,p->done*100/p->plan->n,__ATOMIC_RELEASE);
        LightLock_Unlock(&p->lock);
    }
    if(p->pipelined)buffer_return(p,buffer);else free(buffer);
    curl_easy_cleanup(c);
}

static char *load_playlist(const char *url,const source_t *s,char *final,size_t cap)
{
    long status=0;char err[160];
    if(!http_url(url))return NULL;
    final[0]=0;
    char *text=net_get2_final(url,s->referer,s->origin,&status,NULL,err,sizeof err,12000,final,cap);
    if(!text||status!=200){free(text);return NULL;}
    if(!final[0])snprintf(final,cap,"%s",url);
    return text;
}
/* Signed CDN URLs can change on each source lookup. The canonical plan
 * preserves playlist structure, resource order, path and non-auth query.
 * If a signed URL changes, compare actual cached media before reuse. */
static void hash_text(mbedtls_sha256_context *ctx,const char *s)
{mbedtls_sha256_update_ret(ctx,(const unsigned char*)s,strlen(s)+1);}
static int auth_query(const char *p,size_t n)
{
    static const char *names[]={"token","expires","expire","exp","signature","sig","policy","key-pair-id","hdnea","hdntl","hmac","auth","jwt"};
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++)
        if(strlen(names[i])==n&&!strncasecmp(p,names[i],n))return 1;
    return n>=6&&!strncasecmp(p,"x-amz-",6);
}
static void hash_resource(mbedtls_sha256_context *ctx,const char *url,const source_t *source)
{
    CURLU *u=curl_url();
    char *host=NULL,*path=NULL,*query=NULL,*port=NULL;
    if(!u||curl_url_set(u,CURLUPART_URL,url,0)||
       curl_url_get(u,CURLUPART_HOST,&host,0)||curl_url_get(u,CURLUPART_PATH,&path,0)){
        hash_text(ctx,url);goto out;
    }
    /* Some Bee mirrors rotate CDN hostnames. Long content-specific paths
     * can be compared across them, but never by filename/count alone. */
    int signed_path=strlen(path)>=40;
    hash_text(ctx,signed_path&&!strcmp(source->provider,"bee")?"bee-cdn":host);
    curl_url_get(u,CURLUPART_PORT,&port,0);hash_text(ctx,port?port:"");
    hash_text(ctx,path);
    if(!curl_url_get(u,CURLUPART_QUERY,&query,0)){
        for(const char *q=query;*q;){
            const char *end=strchr(q,'&');if(!end)end=q+strlen(q);
            const char *eq=memchr(q,'=',end-q);size_t key=eq?(size_t)(eq-q):(size_t)(end-q);
            if(!signed_path||!auth_query(q,key)){
                mbedtls_sha256_update_ret(ctx,(const unsigned char*)q,end-q);
                hash_text(ctx,"&");
            }
            q=*end?end+1:end;
        }
    }
    hash_text(ctx,"");
out:
    curl_free(host);curl_free(path);curl_free(query);curl_free(port);curl_url_cleanup(u);
}
typedef struct {FILE *file;int mismatch;unsigned bytes,limit;} compare_t;
static size_t compare_write(char *data,size_t sz,size_t count,void *arg)
{
    compare_t *c=arg;size_t n=sz*count,off=0;
    unsigned char buf[4096];
    if(c->limit&&n>c->limit-c->bytes){c->mismatch=1;return 0;}
    while(off<n){
        size_t k=n-off<sizeof buf?n-off:sizeof buf;
        if(fread(buf,1,k,c->file)!=k||memcmp(buf,data+off,k)){
            c->mismatch=1;return 0;
        }
        off+=k;
    }
    c->bytes+=(unsigned)n;return n;
}
/* 1 exact match, 0 changed content, -1 transfer/cancel failure. */
static int verify_resource(pool_t *p,int i)
{
    char path[192],origin[180];
    int packed=p->plan->grouped==2;
    if(packed)snprintf(path,sizeof path,"%s/%s.ts",p->dir,i<(int)p->pack.video_end?"video":"audio");
    else resource_path(p->plan,p->dir,i,path,sizeof path);
    FILE *f=fopen(path,"rb");CURL *c=curl_easy_init();
    if(!f||!c||(packed&&fseek(f,p->pack.entry[i].offset,SEEK_SET))){if(f)fclose(f);if(c)curl_easy_cleanup(c);return -1;}
    compare_t cmp={.file=f,.limit=packed?p->sizes[i]:0};
    pb_curl_prepare(c);
    curl_easy_setopt(c,CURLOPT_URL,p->plan->urls[i]);
    curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"http,https");
    curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS_STR,"http,https");
    curl_easy_setopt(c,CURLOPT_REFERER,p->source->referer);
    curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,30L);
    curl_easy_setopt(c,CURLOPT_SOCKOPTFUNCTION,socket_tune);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,compare_write);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,&cmp);
    curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,xfer);
    curl_easy_setopt(c,CURLOPT_XFERINFODATA,p);
    struct curl_slist *headers=NULL;
    if(p->source->origin[0]){
        snprintf(origin,sizeof origin,"Origin: %s",p->source->origin);
        headers=curl_slist_append(headers,origin);
        curl_easy_setopt(c,CURLOPT_HTTPHEADER,headers);
    }
    CURLcode rc=curl_easy_perform(c);long status=0;
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    int end=packed?(cmp.bytes==cmp.limit?EOF:0):fgetc(f);
    fclose(f);curl_easy_cleanup(c);curl_slist_free_all(headers);
    if(cancelled(p->job))return -1;
    if(status==200&&cmp.mismatch)return 0;
    if(rc!=CURLE_OK||status!=200)return -1;
    return end==EOF&&cmp.bytes>0?1:0;
}
static int verify_cached_track(pool_t *p,int begin,int end,int *checked)
{
    int first=-1,last=-1;
    for(int i=begin;i<end && !stopped(p);i++){
        if(p->sizes[i]) {first=last=i;break;}
    }
    for(int i=end-1;first>=0 && i>first && !stopped(p);i--){
        if(p->sizes[i]) {last=i;break;}
    }
    if (stopped(p)) return -1;
    if(first<0)return 1;
    int r=verify_resource(p,first);(*checked)++;
    if(r!=1||last==first)return r;
    (*checked)++;return verify_resource(p,last);
}

static int write_index(pool_t *p,const char *v,const char *a)
{
    char path[192],master[640];
    if(a){
        snprintf(path,sizeof path,"%s/video.m3u8",p->dir);
        if(write_atomic(path,v))return -1;
        snprintf(path,sizeof path,"%s/audio.m3u8",p->dir);
        if(write_atomic(path,a))return -1;
        snprintf(master,sizeof master,
            "#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"a\",NAME=\"a\",DEFAULT=YES,AUTOSELECT=YES,URI=\"file:%s/audio.m3u8\"\n#EXT-X-STREAM-INF:BANDWIDTH=1000000,AUDIO=\"a\"\nfile:%s/video.m3u8\n",p->dir,p->dir);
        v=master;
    }
    snprintf(path,sizeof path,"%s/index.m3u8",p->dir);
    return write_atomic(path,v);
}
static int write_files(pool_t *p)
{
    char path[192],temp[208];
    snprintf(path,sizeof path,"%s/files.txt",p->dir);
    snprintf(temp,sizeof temp,"%s.part",path);
    FILE *f=fopen(temp,"w");if(!f)return -1;
    int ok=1;
    for(int i=0;i<p->plan->n;i++){
        if(stopped(p)){ok=0;break;}
        /* Each closed file was already checked before the atomic rename. */
        unsigned size=p->sizes[i];
        if(!size||fprintf(f,"%05d.%s %u\n",i,extension(p->plan->kind[i]),size)<=0){ok=0;break;}
    }
    if(fflush(f)||ferror(f))ok=0;
    if(fclose(f))ok=0;
    if(ok){remove(path);if(!rename(temp,path))return 0;}
    remove(temp);return -1;
}
int download_hls(download_job *j,const source_t *source)
{
    if(!source->hls)return UNSUPPORTED;
    char final[2048]="",vu[2048]="",au[2048]="";
    char *master=source->master?strdup(source->master):load_playlist(source->url,source,final,sizeof final);
    char *video=NULL,*audio=NULL,*vloc=NULL,*aloc=NULL;
    char *vurl=NULL,*aurl=NULL;
    plan_t plan={0};
    pool_t p={.job=j,.source=source,.plan=&plan};
    int ret=UNSUPPORTED;
    if(cancelled(j)) goto out;
    if(!master || strncmp(master,"#EXTM3U",7)) goto unavailable;
    const char *base=final[0]?final:source->final_url[0]?source->final_url:source->url;
    if(strstr(master,"#EXT-X-STREAM-INF")){
        vurl=vp_download_variant(base,master,j->maxq,&aurl);
        if (!vurl) goto out;
        video=load_playlist(vurl,source,vu,sizeof vu);
        if(aurl)audio=load_playlist(aurl,source,au,sizeof au);
        if(!video || strncmp(video,"#EXTM3U",7) ||
           (aurl && (!audio || strncmp(audio,"#EXTM3U",7)))) goto unavailable;
    }else{
        video=strdup(master);snprintf(vu,sizeof vu,"%s",base);
        if(!video)goto out;
    }
    if(cancelled(j))goto out;
    download_path(&j->entry,"segments",p.dir,sizeof p.dir);
    unsigned char hash[32];char raw[65],digest[65];
    mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
    int hrc=mbedtls_sha256_starts_ret(&ctx,0);
    hrc|=mbedtls_sha256_update_ret(&ctx,(unsigned char*)"DL4",4);
    hrc|=mbedtls_sha256_update_ret(&ctx,(unsigned char*)vu,strlen(vu)+1);
    hrc|=mbedtls_sha256_update_ret(&ctx,(unsigned char*)video,strlen(video)+1);
    if(audio){
        hrc|=mbedtls_sha256_update_ret(&ctx,(unsigned char*)au,strlen(au)+1);
        hrc|=mbedtls_sha256_update_ret(&ctx,(unsigned char*)audio,strlen(audio)+1);
    }
    hrc|=mbedtls_sha256_finish_ret(&ctx,hash);mbedtls_sha256_free(&ctx);
    if(hrc)goto out;
    for(int i=0;i<32;i++)snprintf(raw+i*2,3,"%02x",hash[i]);
    /* Preserve existing flat/grouped partials. New unencrypted TS
     * episodes use a packed journal and local HLS byte ranges. */
    char marker[192];
    struct stat st_layout;
    snprintf(marker,sizeof marker,"%s/manifest",p.dir);
    int fresh=stat(marker,&st_layout)!=0;
    snprintf(marker,sizeof marker,"%s/pack.idx",p.dir);
    int haspack=!stat(marker,&st_layout);
    int canpack=!strstr(video,"#EXT-X-MAP")&&!strstr(video,".aac")&&
        (!audio||(!strstr(audio,"#EXT-X-MAP")&&!strstr(audio,".aac")));
    plan.grouped=haspack|| (fresh&&canpack)?2:fresh?1:0;
    if(!plan.grouped){
        snprintf(marker,sizeof marker,"%s/g000",p.dir);
        plan.grouped=!stat(marker,&st_layout)&&S_ISDIR(st_layout.st_mode);
    }
    if(parse_plan(&plan,vu,video,p.dir,0))goto out;
    int video_end=plan.n;
    vloc=plan.local;plan.local=NULL;plan.len=plan.alloc=0;
    if(audio){
        if(parse_plan(&plan,au,audio,p.dir,1))goto out;
        aloc=plan.local;plan.local=NULL;plan.len=plan.alloc=0;
    }
    if(plan.grouped==2){
        for(int i=0;i<plan.n;i++)if(plan.kind[i]!=MEDIA_TS){plan.grouped=0;break;}
    }
    app_log("download: resumable %s HLS, %d resources (%s)",audio?"split":"muxed",plan.n,plan.grouped==2?"packed":"files");
    mbedtls_sha256_init(&ctx);mbedtls_sha256_starts_ret(&ctx,0);
    hash_text(&ctx,plan.grouped==2?"ANI3DS-DL5":"ANI3DS-DL4");hash_text(&ctx,source->provider);
    hash_text(&ctx,vloc);hash_text(&ctx,aloc?aloc:"");
    for(int i=0;i<plan.n;i++)hash_resource(&ctx,plan.urls[i],source);
    mbedtls_sha256_finish_ret(&ctx,hash);mbedtls_sha256_free(&ctx);
    for(int i=0;i<32;i++)snprintf(digest+i*2,3,"%02x",hash[i]);
    char manifest[192],old[65]="",oldraw[65]="",manifest_text[140];
    snprintf(manifest,sizeof manifest,"%s/manifest",p.dir);
    FILE *f=fopen(manifest,"rb");
    if(f){
        if(fgets(old,sizeof old,f)&&fgetc(f)=='\n')fgets(oldraw,sizeof oldraw,f);
        fclose(f);
    }
    ret=-1;
    int reset=strcmp(digest,old)!=0;
    p.sizes=calloc(plan.n,sizeof *p.sizes);
    if(!p.sizes){snprintf(j->error,sizeof j->error,"Not enough memory for download");goto out;}
    if(!reset&&plan.grouped==2){
        if(pack_open(&p.pack,p.dir,digest,plan.n,video_end,0,1)){
            snprintf(j->error,sizeof j->error,"Packed resume index unreadable");goto out;
        }
        for(int i=0;i<plan.n;i++)p.sizes[i]=p.pack.entry[i].size;
        app_log("download: packed journal recovered %lu resources",(unsigned long)p.pack.count);
    }else if(!reset&&resume_scan(&p,digest))goto out;
    if(!reset&&strcmp(raw,oldraw)){
        int checked=0;
        int verified=verify_cached_track(&p,0,video_end,&checked);
        if(verified==1&&aloc)verified=verify_cached_track(&p,video_end,plan.n,&checked);
        if(verified<0){snprintf(j->error,sizeof j->error,"Could not verify resumed segments");goto out;}
        reset=verified==0;
        app_log("download: renewed URLs, %d cached samples checked (%s)",checked,reset?"changed":"matched");
    }
    if(reset){
        pack_close(&p.pack);
        memset(p.sizes,0,plan.n*sizeof *p.sizes);
        app_log("download: new or changed segment manifest");
        download_remove_cache(&j->entry);
        struct stat st;
        if(!stat(p.dir,&st)||mkdir(p.dir,0777)){
            snprintf(j->error,sizeof j->error,"Cannot reset HLS manifest");goto out;
        }
    }
    if (plan.grouped==1) {
        for (int i=0;i<plan.n;i+=DOWNLOAD_GROUP) {
            if (cancelled(j)) goto out;
            snprintf(marker,sizeof marker,"%s/g%03d",p.dir,i/DOWNLOAD_GROUP);
            if (mkdir(marker,0777) && (stat(marker,&st_layout) || !S_ISDIR(st_layout.st_mode))) {
                snprintf(j->error,sizeof j->error,"Cannot create segment directory");goto out;
            }
        }
    }
    if(plan.grouped==2&&reset&&pack_open(&p.pack,p.dir,digest,plan.n,video_end,1,1)){
        snprintf(j->error,sizeof j->error,"Cannot create packed download");goto out;
    }
    snprintf(manifest_text,sizeof manifest_text,"%s\n%s",digest,raw);
    if(reset||strcmp(raw,oldraw)){
        if(write_atomic(manifest,manifest_text)){snprintf(j->error,sizeof j->error,"Cannot save manifest");goto out;}
    }
    LightLock_Init(&p.lock);
    unsigned total=0;
    for(int i=0;i<plan.n;i++){
        unsigned size=p.sizes[i];
        if(size){
            if(size>TOTAL_CAP-total){snprintf(j->error,sizeof j->error,"Episode exceeds size limit");goto out;}
            total+=size;p.done++;
        }
    }
    __atomic_store_n(&j->bytes_live,total,__ATOMIC_RELEASE);
    __atomic_store_n(&j->percent,p.done*100/plan.n,__ATOMIC_RELEASE);
    app_log("download: cached %d/%d segments (%u bytes)",p.done,plan.n,total);
    int n=j->parallel<1?1:j->parallel>9?9:j->parallel;
    if(n>plan.n-p.done)n=plan.n-p.done;
    if(plan.grouped==2){
        if(n>0)pipe_init(&p,n);
        LightLock_Init(&p.submit_lock);
        LightEvent_Init(&p.writer_ready,RESET_ONESHOT);
        LightEvent_Init(&p.writer_done,RESET_ONESHOT);
        p.writer=threadCreate(packed_writer,&p,64*1024,0x33,-2,false);
        if(!p.writer){snprintf(j->error,sizeof j->error,"Cannot start SD writer");goto out;}
    }
    u64 transfer_start=osGetTime();
    Thread th[9];int count=0;bool new3ds=false;
    APT_CheckNew3DS(&new3ds);
    for(int i=0;i<n;i++){
        int core=!j->eco&&new3ds&&(i&1)?2:-2;
        Thread t=threadCreate(fetch_worker,&p,64*1024,0x34,core,false);
        if(!t&&core==2)t=threadCreate(fetch_worker,&p,64*1024,0x34,-2,false);
        if(t)th[count++]=t;
    }
    if(!count&&p.done<plan.n)fetch_worker(&p);
    for(int i=0;i<count;i++){threadJoin(th[i],U64_MAX);threadFree(th[i]);}
    if(p.writer){
        if(p.pipelined){
            LightLock_Lock(&p.pipe_lock);p.writer_stop=1;LightLock_Unlock(&p.pipe_lock);
            LightSemaphore_Release(&p.ready_items,1);
        }else{p.writer_stop=1;LightEvent_Signal(&p.writer_ready);}
        threadJoin(p.writer,U64_MAX);threadFree(p.writer);p.writer=NULL;
        app_log("download: %s writer %u ms, aggregate worker wait %u ms",p.pipelined?"pipelined":"synchronous",p.write_ms,p.wait_ms);
        pipe_free(&p);
        int bad=p.pack.bad;
        for(int i=0;i<2;i++)if(p.pack.media[i]){
            if(fclose(p.pack.media[i]))bad=1;
            p.pack.media[i]=NULL;
        }
        if(p.pack.index){if(fclose(p.pack.index))bad=1;p.pack.index=NULL;}
        if(bad){p.failed=1;snprintf(p.error,sizeof p.error,"Packed SD write failed");}
    }else save_resume(&p,digest);
    app_log("download: %d resources, %u new bytes in %lums", p.done,
        __atomic_load_n(&j->bytes_live,__ATOMIC_ACQUIRE)-total,(unsigned long)(osGetTime()-transfer_start));
    if(p.unsupported&&!cancelled(j)){ret=UNSUPPORTED;goto out;}
    if(!cancelled(j)&&!p.failed&&p.done==plan.n){
        int height=0;
        char path[192];snprintf(path,sizeof path,"%s/index.m3u8",p.dir);
        if(plan.grouped==2){
            char *v=pack_playlist(&p.pack,p.dir,vloc,0,video_end);
            char *a=aloc?pack_playlist(&p.pack,p.dir,aloc,video_end,plan.n):NULL;
            if(!v||(aloc&&!a)){free(v);free(a);snprintf(j->error,sizeof j->error,"Cannot build packed playlist");goto out;}
            free(vloc);free(aloc);vloc=v;aloc=a;
        }
        if(!write_index(&p,vloc,aloc)&&(plan.grouped==2?pack_complete(p.dir,plan.n,p.pack.total):!write_files(&p))){
            if(vp_probe_local_video(path,j->maxq,&height)){
                ret=UNSUPPORTED;goto out;
            }
            j->entry.height=height;j->entry.segments=plan.n;j->entry.grouped=plan.grouped;
            j->entry.bytes=__atomic_load_n(&j->bytes_live,__ATOMIC_ACQUIRE);
            if(!download_publish(&j->entry))ret=0;
        }
    }
    if(ret)snprintf(j->error,sizeof j->error,"%s",cancelled(j)?"Download paused":p.error[0]?p.error:"Incomplete HLS download");
    goto out;
unavailable:
    ret=-1;
    snprintf(j->error,sizeof j->error,"Playlist unavailable. Retry to resume");
out:
    pipe_free(&p);
    pack_close(&p.pack);
    free(p.sizes);
    /* Once the metadata has been published, a simultaneous pause must
     * not make the caller unlink subtitles from the completed episode. */
    if(ret && cancelled(j))ret=-1;
    if(ret==UNSUPPORTED)app_log("download: unsupported playlist/resources; using existing MP4 downloader");
    free(master);free(video);free(audio);free(vurl);free(aurl);free(vloc);free(aloc);free_plan(&plan);
    return ret;
}
