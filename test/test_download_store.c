#include "download.h"
#include "download_rate.h"
#include "download_pack.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void)
{
    download_rate r={0};
    assert(download_rate_sample(&r,1000,60000000)==0);
    assert(download_rate_sample(&r,1500,60500000)==1000000);
    assert(download_rate_sample(&r,2000,60500000)==500000);
    assert(download_rate_sample(&r,2500,61500000)==1000000);
    assert(download_rate_sample(&r,3000,62000000)==1000000);
    for (int i=1;i<=4;i++) {
        unsigned speed=download_rate_sample(&r,3000+500*i,62000000);
        if (i==4) assert(speed==0);
    }
    assert(download_rate_sample(&r,5500,61000000)==0);
    assert(download_rate_sample(&r,6000,61500000)==1000000);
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
    download_entry library[6];
    download_entry_init(&library[0],&a,"4","sub","en");
    download_entry_init(&library[1],&a,"2","dub","en");
    download_entry_init(&library[2],&a,"2","sub","de");
    download_entry_init(&library[3],&a,"1","sub","en");
    download_entry_init(&library[4],&a,"2","sub","en");
    download_entry_init(&library[5],&a,"1.5","sub","en");
    assert(download_next(library,4,3)==-1);
    assert(download_next(library,6,3)==4);
    assert(download_next(library,6,4)==-1);
    assert(download_next(library,6,5)==-1);
    assert(download_next(library,6,-1)==-1);
    strcpy(library[4].al,"5678");
    assert(download_next(library,6,3)==-1);
    mkdir(DOWNLOAD_DIR,0700);
    download_delete(&x);
    char p[160];
    download_path(&x,"mp4",p,sizeof p);
    FILE *f=fopen(p,"wb"); assert(f);
    assert(fwrite("abc",1,3,f)==3); fclose(f);
    assert(!download_exists(&x)); /* incomplete, no published metadata */
    const char *op="{\"found\":true,\"results\":[{\"skipType\":\"op\",\"interval\":{\"startTime\":2,\"endTime\":80},\"episodeLength\":1300}]}";
    skip_track times;
    assert(download_save_times(&x,"not json")==-1);
    assert(download_save_times(&x,op)==0);
    download_read_times(&x,&times);
    assert(skip_target(&times,3,1300)==80);
    assert(skip_target(&times,6,1300)<0);
    download_read_times(&x,&times);
    assert(skip_target(&times,3,1200)<0);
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
    download_read_times(&x,&times);
    assert(!skip_visible(&times,SKIP_OP,1300));
    for (int i=0;i<3;i++) {
        const char *number[]={"10","2","1"};
        download_entry t;
        download_entry_init(&t,&a,number[i],"sub","en");
        download_path(&t,"mp4",p,sizeof p);
        f=fopen(p,"wb"); assert(f); fputs("abc",f); fclose(f);
        t.height=480;t.bytes=3;assert(!download_publish(&t));
    }
    assert(download_list(list,3)==3);
    assert(!strcmp(list[0].ep,"1") && !strcmp(list[1].ep,"2") && !strcmp(list[2].ep,"10"));
    for (int i=0;i<3;i++)assert(!download_delete(&list[i]));
    download_pending queue[2]={{.entry=x,.maxq=480},{.entry=y,.maxq=720,.failed=1}};
    download_pending loaded[2];
    assert(!download_queue_save(queue,2));
    assert(download_queue_load(loaded,2)==2);
    assert(!strcmp(loaded[0].entry.key,x.key) && loaded[0].maxq==480);
    assert(loaded[1].failed==1 && loaded[1].maxq==720);
    assert(!rename(DOWNLOAD_DIR "/queue.txt",DOWNLOAD_DIR "/queue.bak"));
    assert(download_queue_load(loaded,2)==2);
    queue[0].maxq=360;
    assert(!download_queue_save(queue,1));
    assert(download_queue_load(loaded,2)==1 && loaded[0].maxq==480);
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
    /* DL4 crosses the group boundary. A misplaced or truncated file must fail. */
    assert(!mkdir(dir,0700));
    snprintf(path,sizeof path,"%s/index.m3u8",dir);
    f=fopen(path,"wb"); assert(f); fputs("#EXTM3U",f); fclose(f);
    snprintf(path,sizeof path,"%s/files.txt",dir);
    FILE *sizes=fopen(path,"wb"); assert(sizes);
    x.grouped=1;
    x.segments=DOWNLOAD_GROUP+2;
    x.bytes=x.segments*3;
    for(int i=0;i<x.segments;i++){
        if(!(i%DOWNLOAD_GROUP)){
            snprintf(path,sizeof path,"%s/g%03d",dir,i/DOWNLOAD_GROUP);
            assert(!mkdir(path,0700));
        }
        snprintf(path,sizeof path,"%s/g%03d/%05d.ts",dir,i/DOWNLOAD_GROUP,i);
        f=fopen(path,"wb"); assert(f); fputs("abc",f); fclose(f);
        fprintf(sizes,"%05d.ts 3\n",i);
    }
    fclose(sizes);
    assert(!download_publish(&x) && download_exists(&x));
    assert(download_list(list,3)==1 && list[0].grouped);
    f=fopen(path,"wb"); assert(f); fputs("ab",f); fclose(f);
    assert(!download_exists(&x));
    assert(!remove(path));
    assert(!download_exists(&x));
    snprintf(path,sizeof path,"%s/g001/00033.tmp",dir);
    f=fopen(path,"wb"); assert(f); fputs("abc",f); fclose(f);
    assert(!download_exists(&x));
    assert(!download_delete(&x));
    /* DL5 packed episode can coexist with the old library and deletes cleanly. */
    assert(!mkdir(dir,0700));
    char digest[65];memset(digest,'a',64);digest[64]=0;
    snprintf(path,sizeof path,"%s/manifest",dir);f=fopen(path,"wb");assert(f);fprintf(f,"%s\n",digest);fclose(f);
    download_pack pack;assert(!pack_open(&pack,dir,digest,2,1,1,1));
    assert(!pack_append(&pack,1,"def",NULL,3));
    assert(!pack_append(&pack,0,"abc",NULL,3));assert(!pack_close(&pack));
    snprintf(path,sizeof path,"%s/index.m3u8",dir);f=fopen(path,"wb");assert(f);fputs("#EXTM3U",f);fclose(f);
    x.grouped=2;x.segments=2;x.bytes=6;
    assert(!download_publish(&x)&&download_exists(&x));
    assert(download_list(list,3)==1&&list[0].grouped==2);
    snprintf(path,sizeof path,"%s/audio.ts",dir);assert(!truncate(path,1));
    assert(!download_exists(&x));assert(!download_delete(&x));
    assert(!rmdir(DOWNLOAD_DIR));
    puts("Offline next, ordering, AniSkip, cache validation and queue migration passed");
    return 0;
}
