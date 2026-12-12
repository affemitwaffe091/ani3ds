#include "download.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void)
{
    anime_t a={0};
    strcpy(a.id,"test-provider"); strcpy(a.al,"12345"); strcpy(a.title,"Test title");
    download_entry x,y,list[3];
    download_entry_init(&x,&a,"1","sub","en");
    download_entry_init(&y,&a,"1","dub","en");
    assert(strcmp(x.key,y.key));
    download_entry_init(&y,&a,"1","sub","es");
    assert(strcmp(x.key,y.key));
    strcpy(a.id,"updated-provider-id");
    download_entry_init(&y,&a,"1","sub","en");
    assert(!strcmp(x.key,y.key));
    mkdir(DOWNLOAD_DIR,0700);
    download_delete(&x);
    char p[160];
    download_path(&x,"mp4",p,sizeof p);
    FILE *f=fopen(p,"wb"); assert(f);
    assert(fwrite("abc",1,3,f)==3); fclose(f);
    assert(!download_exists(&x)); /* incomplete, no published metadata */
    x.height=480; x.bytes=3;
    assert(!download_publish(&x));
    assert(download_exists(&x));
    assert(download_list(list,3)==1);
    assert(!strcmp(list[0].title,x.title));
    assert(list[0].bytes==3 && list[0].height==480);
    f=fopen(p,"ab"); assert(f); fputc('d',f); fclose(f);
    assert(!download_exists(&x)); /* mismatched size */
    assert(!download_delete(&x));
    assert(!download_list(list,3));
    download_pending queue[2]={{.entry=x,.maxq=480},{.entry=y,.maxq=720,.failed=1}};
    download_pending loaded[2];
    assert(!download_queue_save(queue,2));
    assert(download_queue_load(loaded,2)==2);
    assert(!strcmp(loaded[0].entry.key,x.key) && loaded[0].maxq==480);
    assert(loaded[1].failed==1 && loaded[1].maxq==720);
    assert(!rename(DOWNLOAD_DIR "/queue.txt",DOWNLOAD_DIR "/queue.bak"));
    assert(download_queue_load(loaded,2)==2);
    assert(!download_queue_save(queue,1));
    assert(download_queue_load(loaded,2)==1);
    assert(!download_queue_save(queue,0));
    assert(download_queue_load(loaded,2)==0);
    remove(DOWNLOAD_DIR "/queue.txt");
    /* Version-2 HLS library entry must not expose missing segments. */
    char dir[160], path[200];
    download_path(&x,"segments",dir,sizeof dir);
    mkdir(dir,0700);
    snprintf(path,sizeof path,"%s/00000.ts",dir);
    f=fopen(path,"wb"); assert(f); fputs("abc",f); fclose(f);
    snprintf(path,sizeof path,"%s/index.m3u8",dir);
    f=fopen(path,"wb"); assert(f); fputs("#EXTM3U",f); fclose(f);
    snprintf(path,sizeof path,"%s/files.txt",dir);
    f=fopen(path,"wb"); assert(f); fputs("00000.ts 3\n",f); fclose(f);
    x.segments=1;x.bytes=3;
    assert(!download_publish(&x));assert(download_exists(&x));
    assert(download_list(list,3)==1&&list[0].segments==1);
    snprintf(path,sizeof path,"%s/00000.ts",dir);remove(path);
    assert(!download_exists(&x));
    assert(!download_delete(&x));
    rmdir(DOWNLOAD_DIR);
    return 0;
}
