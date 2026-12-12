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
    rmdir(DOWNLOAD_DIR);
    return 0;
}
