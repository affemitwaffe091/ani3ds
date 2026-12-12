#include "download_pack.h"
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

static int read_exact(FILE *f,void *v,size_t n){return fread(v,1,n,f)==n;}
static int write_exact(FILE *f,const void *v,size_t n){return fwrite(v,1,n,f)==n;}
static uint32_t crc(const void *p,size_t n){return (uint32_t)crc32(0,p,n);}
static FILE *open_file(const char *dir,const char *name,const char *mode)
{
    char path[256];
    if(snprintf(path,sizeof path,"%s/%s",dir,name)>=(int)sizeof path)return NULL;
    return fopen(path,mode);
}
int pack_close(download_pack *p)
{
    int bad=p->bad;
    for(int i=0;i<2;i++)if(p->media[i]&&fclose(p->media[i]))bad=1;
    if(p->index&&fclose(p->index))bad=1;
    free(p->entry);memset(p,0,sizeof *p);return bad?-1:0;
}
int pack_open(download_pack *p,const char *dir,const char *digest,uint32_t n,uint32_t video_end,int create,int writable)
{
    memset(p,0,sizeof *p);
    if(!n||n>PACK_MAX_SEGMENTS||!video_end||video_end>n)return -1;
    p->n=n;p->video_end=video_end;p->entry=calloc(n,sizeof *p->entry);
    if(!p->entry)return -1;
    const char *mode=create?"w+b":writable?"r+b":"rb";
    p->index=open_file(dir,"pack.idx",mode);
    p->media[0]=open_file(dir,"video.ts",mode);
    if(video_end<n)p->media[1]=open_file(dir,"audio.ts",mode);
    if(!p->index||!p->media[0]||(video_end<n&&!p->media[1]))goto fail;
    unsigned char header[80]={0};uint32_t vals[3]={n,video_end,0};
    if(create){
        if(!digest)goto fail;
        memcpy(header,"ADP1",4);memcpy(header+4,digest,64);memcpy(header+68,vals,8);
        vals[2]=crc(header,76);memcpy(header+76,&vals[2],4);
        if(!write_exact(p->index,header,sizeof header)||fflush(p->index))goto fail;
    }else{
        if(!read_exact(p->index,header,sizeof header)||memcmp(header,"ADP1",4)||
           (digest&&memcmp(header+4,digest,64)))goto fail;
        memcpy(vals,header+68,12);
        if(vals[0]!=n||vals[1]!=video_end||vals[2]!=crc(header,76))goto fail;
        uint64_t length[2]={0};
        for(int i=0;i<2;i++)if(p->media[i]){
            struct stat st;if(fstat(fileno(p->media[i]),&st)||st.st_size<0||st.st_size>PACK_LIMIT)goto fail;
            length[i]=st.st_size;
        }
        uint32_t rec[4];
        while(read_exact(p->index,rec,sizeof rec)){
            uint32_t id=rec[0],off=rec[1],size=rec[2];
            if(rec[3]!=crc(rec,12)||id>=n||p->entry[id].size||!size||size>PACK_RESOURCE_LIMIT)break;
            int tr=id>=video_end;
            if(off!=p->end[tr]||size>PACK_LIMIT-off||(uint64_t)off+size>length[tr]||
               size>PACK_LIMIT-p->total)break;
            p->entry[id]=(pack_entry){off,size};p->end[tr]=off+size;p->count++;p->total+=size;
        }
        if(ferror(p->index))goto fail;
        if(writable){
            long pos=80L+16L*p->count;
            clearerr(p->index);
            if(fseek(p->index,pos,SEEK_SET))goto fail;
            /* Overwrite uncommitted data at the last valid offsets. Truncate
             * the journal only when it actually contains an invalid tail. */
            struct stat st;if(fstat(fileno(p->index),&st))goto fail;
            if(st.st_size!=pos&&ftruncate(fileno(p->index),pos))goto fail;
            for(int i=0;i<2;i++)if(p->media[i]&&fseek(p->media[i],p->end[i],SEEK_SET))goto fail;
        }
    }
    return 0;
fail:
    pack_close(p);return -1;
}
int pack_append(download_pack *p,uint32_t id,const void *data,FILE *spill,uint32_t size)
{
    if(p->bad||id>=p->n||p->entry[id].size||!size||size>PACK_RESOURCE_LIMIT||size>PACK_LIMIT-p->total)return -1;
    int tr=id>=p->video_end;FILE *f=p->media[tr];
    const char *op="missing media file";errno=0;
    if(!f)goto fail;
    if(spill){
        op="spill buffer allocation";
        unsigned char *buf=malloc(128*1024);if(!buf)goto fail;
        uint32_t left=size;op="spill seek";int ok=!fseek(spill,0,SEEK_SET);
        while(ok&&left){
            size_t k=left<128*1024?left:128*1024;
            op="spill read";ok=read_exact(spill,buf,k);
            if(ok){op="media write";ok=write_exact(f,buf,k);}
            left-=k;
        }
        int saved=errno;free(buf);errno=saved;if(!ok)goto fail;
    }else{
        op="media write";if(!data||!write_exact(f,data,size))goto fail;
    }
    op="media flush";if(fflush(f)||ferror(f))goto fail;
    uint32_t rec[4]={id,p->end[tr],size,0};rec[3]=crc(rec,12);
    op="journal write";if(!write_exact(p->index,rec,sizeof rec))goto fail;
    op="journal flush";if((p->count%16)==15&&fflush(p->index))goto fail;
    p->entry[id]=(pack_entry){p->end[tr],size};p->end[tr]+=size;p->count++;p->total+=size;
    return 0;
fail:p->bad=1;p->error_op=op;p->error_no=errno;p->error_id=id;return -1;
}

int pack_complete(const char *dir,uint32_t n,uint64_t total)
{
    FILE *f=open_file(dir,"pack.idx","rb");if(!f)return 0;
    unsigned char header[80];uint32_t vals[3]={0};
    int ok=read_exact(f,header,sizeof header);fclose(f);
    if(!ok||memcmp(header,"ADP1",4))return 0;
    memcpy(vals,header+68,12);
    if(vals[0]!=n||vals[2]!=crc(header,76))return 0;
    char digest[65];
    f=open_file(dir,"manifest","rb");
    if(!f)return 0;
    ok=read_exact(f,digest,64)&&fgetc(f)=='\n';
    fclose(f);digest[64]=0;
    if(!ok||memcmp(header+4,digest,64))return 0;
    download_pack p;
    if(pack_open(&p,dir,digest,n,vals[1],0,0))return 0;
    ok=p.count==n&&p.total==total;
    pack_close(&p);return ok;
}


/* Rebuild only internally generated local resource lines; do not copy any
 * remote URI into the packed playback manifest. */
static int add_line(char **out,size_t *len,size_t *cap,const char *line)
{
    size_t n=strlen(line);
    if(*len+n+2>4u*1024*1024)return -1;
    if(*len+n+2>*cap){
        size_t next=*cap?*cap:4096;
        while(next<*len+n+2)next*=2;
        char *buf=realloc(*out,next);if(!buf)return -1;
        *out=buf;*cap=next;
    }
    memcpy(*out+*len,line,n);*len+=n;
    (*out)[(*len)++]='\n';(*out)[*len]=0;
    return 0;
}
char *pack_playlist(const download_pack *p,const char *dir,const char *text,uint32_t start,uint32_t end)
{
    if(!p||!p->entry||start>=end||end>p->n||
       (start<p->video_end&&end>p->video_end))return NULL;
    char *copy=strdup(text),*save=NULL,*out=NULL;
    size_t len=0,cap=0;uint32_t i=start;
    if(!copy)return NULL;
    int first=1;
    for(char *l=strtok_r(copy,"\n",&save);l;l=strtok_r(NULL,"\n",&save)){
        if(first){
            first=0;
            if(strcmp(l,"#EXTM3U")||add_line(&out,&len,&cap,l)||
               add_line(&out,&len,&cap,"#EXT-X-VERSION:4"))goto fail;
            continue;
        }
        if(!strncmp(l,"#EXT-X-VERSION:",15))continue;
        if(!strncmp(l,"file:",5)){
            if(i>=end||!p->entry[i].size)goto fail;
            char expected[256],range[80],url[256];
            if(snprintf(expected,sizeof expected,"file:%s/%05lu.ts",dir,(unsigned long)i)>=(int)sizeof expected||
               strcmp(l,expected))goto fail;
            snprintf(range,sizeof range,"#EXT-X-BYTERANGE:%lu@%lu",
                (unsigned long)p->entry[i].size,(unsigned long)p->entry[i].offset);
            if(snprintf(url,sizeof url,"file:%s/%s.ts",dir,i<p->video_end?"video":"audio")>=(int)sizeof url||
               add_line(&out,&len,&cap,range)||add_line(&out,&len,&cap,url))goto fail;
            i++;continue;
        }
        if(*l!='#'||add_line(&out,&len,&cap,l))goto fail;
    }
    free(copy);
    if(i==end)return out;
    free(out);return NULL;
fail:free(copy);free(out);return NULL;
}
