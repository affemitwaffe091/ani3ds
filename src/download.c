#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <inttypes.h>
#include <errno.h>
#include "download.h"
#include "download_retry.h"
#include "net.h"
#include "vp.h"
#include "app.h"

static int cancelled(download_job *j)
{
    return __atomic_load_n(&j->cancel,__ATOMIC_ACQUIRE);
}
static void progress(void *arg, int percent)
{
    download_job *j = arg;
    __atomic_store_n(&j->percent,percent,__ATOMIC_RELEASE);
}

static void download_attempt(download_job *j)
{
    download_entry *e = &j->entry;
    source_t *sources = NULL;
    int n = 0;
    char part[160], video[160], sub[160];
    download_path(e,"mp4.part",part,sizeof part);
    download_path(e,"mp4",video,sizeof video);
    download_path(e,"vtt",sub,sizeof sub);
    j->result = -1;
    if (download_exists(e)) { snprintf(j->error,sizeof j->error,"Already downloaded"); return; }
    mkdir(DOWNLOAD_DIR,0777);
    char abandoned[160];
    download_path(e,"meta",abandoned,sizeof abandoned); remove(abandoned);
    download_path(e,"meta.part",abandoned,sizeof abandoned); remove(abandoned);
    remove(video); remove(part); remove(sub);
    if (cancelled(j)) goto done;
    n = ani_sources(e->id,e->ep,e->mode,&sources,j->error,sizeof j->error);
    if (n <= 0 || cancelled(j)) goto done;
    ani_select_subtitles(sources,n,e->lang);
    int k;
    do {
        if (cancelled(j)) goto done;
        k = ani_pick(sources,n,j->maxq,j->error,sizeof j->error);
    } while (k == -2);
    if (k < 0 || cancelled(j)) goto done;
    source_t *s = &sources[k];
    char skip[180];
    if (skip_url(skip,sizeof skip,s->mal,e->ep)) {
        skip_track cached;
        download_read_times(e,&cached);
        if (!cached.range[0].length && !cached.range[1].length && !cancelled(j)) {
            long status=0;
            char *body=net_skip_get(skip,&status);
            if (body && status==200 && !download_save_times(e,body))
                app_log("download: saved AniSkip timings");
            free(body);
        }
    }
    if (cancelled(j)) goto done;
    if (s->subs[0]) {
        long st=0; size_t len=0; char err[100];
        char *data = NULL;
        for (int i=-1; i<n && !cancelled(j) && !(data && st==200); i++) {
            source_t *h = i<0 ? s : &sources[i];
            if (i>=0 && (strcmp(h->provider,s->provider)||strcmp(h->subs,s->subs)||!strcmp(h->referer,s->referer))) continue;
            free(data);
            data=net_get2(s->subs,h->referer,h->origin,&st,&len,err,sizeof err);
        }
        if (data && st==200 && len>0 && len<=4*1024*1024) {
            FILE *f=fopen(sub,"wb");
            if (f) {
                int ok=fwrite(data,1,len,f)==len;
                if (fclose(f)) ok=0;
                if (!ok) remove(sub);
            }
        }
        free(data);
    }
    if (s->subs[0]) {
        struct stat st;
        j->sub_missing=stat(sub,&st)!=0;
    }
    if (cancelled(j)) goto done;
    vp_net_abort=0;
    __atomic_store_n(&j->phase,1,__ATOMIC_RELEASE);
    if (cancelled(j)) goto done;
    int hr=download_hls(j,s);
    if (hr!=-3) {
        if (!hr) j->result=0;
        goto done;
    }
    if (cancelled(j)) goto done;
    /* A failed MP4 fallback must not destroy a resumable partial download. */
    __atomic_store_n(&j->bytes_live,0,__ATOMIC_RELEASE);
    __atomic_store_n(&j->percent,-1,__ATOMIC_RELEASE);
    vp_max_h=j->maxq;
    vp_master_text=s->master;
    vp_master_url=s->final_url[0]?s->final_url:s->url;
    snprintf(vp_origin,sizeof vp_origin,"%s",s->origin);
    int rc=vp_download(s->url,s->referer,part,s->hls,&e->height,progress,j,j->error,sizeof j->error);
    vp_master_text=vp_master_url=NULL;
    vp_origin[0]=0;
    if (rc || cancelled(j)) goto done;
    struct stat st;
    if (stat(part,&st) || st.st_size<=0) {
        snprintf(j->error,sizeof j->error,"Downloaded file missing"); goto done;
    }
    e->bytes=st.st_size;
    /* Publish metadata last: only fully finalized files appear in the library. */
    if (rename(part,video) || download_publish(e)) {
        remove(video);
        snprintf(j->error,sizeof j->error,"Cannot finalize download on SD card"); goto done;
    }
    download_remove_cache(e);
    j->result=0;
done:
    if(j->result && strstr(j->error,"HTTP 429"))j->rate_limited=1;
    if (j->result) {
        remove(part); remove(sub);
        if (cancelled(j)) snprintf(j->error,sizeof j->error,"Download cancelled");
    }
    app_log("download: %s (%s)", j->result?"failed":"complete",j->result?j->error:e->key);
    ani_sources_free(sources,n>0?n:0);
}

void download_run(void *arg)
{
    download_job *j=arg;
    for(int attempts=0;;attempts++){
        j->retry_sd=j->rate_limited=j->retry_after=0;
        j->sub_missing=0;j->error[0]=0;
        __atomic_store_n(&j->phase,0,__ATOMIC_RELEASE);
        __atomic_store_n(&j->percent,-1,__ATOMIC_RELEASE);
        __atomic_store_n(&j->bytes_live,0,__ATOMIC_RELEASE);
        if(cancelled(j)){j->result=-1;break;}
        download_attempt(j);
        int delay=j->result?download_retry_delay(attempts,cancelled(j),j->retry_sd,j->rate_limited,j->retry_after):0;
        if(!delay)break;
        app_log("download: automatic retry %d/%d in %d s (%s)",attempts+1,DOWNLOAD_RETRY_MAX,delay,j->rate_limited?"HTTP 429":"packed SD error");
        __atomic_store_n(&j->phase,0,__ATOMIC_RELEASE);
        u64 until=osGetTime()+(u64)delay*1000;
        while(!cancelled(j)){
            u64 now=osGetTime();if(now>=until)break;
            __atomic_store_n(&j->retry_seconds,(int)((until-now+999)/1000),__ATOMIC_RELEASE);
            svcSleepThread(100000000LL);
        }
        __atomic_store_n(&j->retry_seconds,0,__ATOMIC_RELEASE);
        if(cancelled(j)){snprintf(j->error,sizeof j->error,"Download cancelled");break;}
    }
    __atomic_store_n(&j->done,1,__ATOMIC_RELEASE);
}
