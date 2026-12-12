#define _GNU_SOURCE
#include <errno.h>
#include "download_pack.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static ssize_t fail_write(void *cookie,const char *buf,size_t n)
{(void)cookie;(void)buf;(void)n;errno=EIO;return -1;}
int main(void)
{
    char dir[]="/tmp/ani3ds-pack-XXXXXX";assert(mkdtemp(dir));
    char digest[65];memset(digest,'a',64);digest[64]=0;
    download_pack p;unsigned char a[188*2],b[188*3];memset(a,0x47,sizeof a);memset(b,0x42,sizeof b);
    char manifest[256];snprintf(manifest,sizeof manifest,"%s/manifest",dir);
    FILE *mf=fopen(manifest,"wb");assert(mf);fprintf(mf,"%s\n",digest);fclose(mf);
    assert(!pack_open(&p,dir,digest,4,2,1,1));
    assert(!pack_append(&p,1,a,NULL,sizeof a));
    assert(!pack_append(&p,2,b,NULL,sizeof b));
    /* Simulate an actual failed write callback after two successful commits.
     * Recovery must retain the journal prefix and never publish the failed ID. */
    assert(!fclose(p.media[0]));
    p.media[0]=fopencookie(NULL,"w",(cookie_io_functions_t){.write=fail_write});
    assert(p.media[0]);
    assert(pack_append(&p,0,b,NULL,sizeof b)<0);
    assert(p.bad&&p.error_op&&p.error_no==EIO&&p.error_id==0);
    assert(p.count==2&&!p.entry[0].size);
    assert(pack_close(&p)<0);
    assert(!pack_open(&p,dir,digest,4,2,0,1));
    assert(p.count==2&&!p.entry[0].size);
    assert(!pack_close(&p));
    char path[256];snprintf(path,sizeof path,"%s/pack.idx",dir);
    FILE *f=fopen(path,"ab");assert(f);fputs("torn",f);fclose(f);
    snprintf(path,sizeof path,"%s/video.ts",dir);f=fopen(path,"ab");assert(f);fputs("uncommitted",f);fclose(f);
    assert(!pack_open(&p,dir,digest,4,2,0,1));assert(p.count==2&&p.entry[1].offset==0);
    assert(!pack_append(&p,0,b,NULL,sizeof b));assert(p.entry[0].offset==sizeof a);
    f=tmpfile();assert(f);assert(fwrite(a,1,sizeof a,f)==sizeof a);
    assert(!pack_append(&p,3,NULL,f,sizeof a));fclose(f);
    assert(!pack_close(&p));assert(pack_complete(dir,4,2*(sizeof a+sizeof b)));
    assert(!pack_complete(dir,4,1));assert(!pack_open(&p,dir,digest,4,2,0,0));
    char local[1024],range[80];
    snprintf(local,sizeof local,"#EXTM3U\n#EXT-X-VERSION:3\n#EXTINF:2,\nfile:%s/00000.ts\n#EXTINF:2,\nfile:%s/00001.ts\n#EXT-X-ENDLIST\n",dir,dir);
    char *playlist=pack_playlist(&p,dir,local,0,2);assert(playlist);
    snprintf(range,sizeof range,"#EXT-X-BYTERANGE:%lu@%lu",(unsigned long)sizeof b,(unsigned long)sizeof a);
    assert(strstr(playlist,range)&&strstr(playlist,"#EXT-X-VERSION:4")&&strstr(playlist,"/video.ts"));
    assert(!strstr(playlist,"00000.ts"));free(playlist);
    assert(!pack_playlist(&p,dir,local,0,3));
    assert(!pack_playlist(&p,dir,"#EXTM3U\nhttps://example.com/a.ts\n",0,1));
    assert(!fseek(p.media[0],p.entry[0].offset,SEEK_SET));unsigned char out[sizeof b];
    assert(fread(out,1,sizeof out,p.media[0])==sizeof out&&!memcmp(out,b,sizeof out));pack_close(&p);
    digest[0]='b';assert(pack_open(&p,dir,digest,4,2,0,0));digest[0]='a';
    snprintf(path,sizeof path,"%s/audio.ts",dir);assert(!truncate(path,1));
    assert(!pack_complete(dir,4,2*(sizeof a+sizeof b)));
    const char *names[]={"pack.idx","video.ts","audio.ts","manifest"};
    for(int i=0;i<4;i++){snprintf(path,sizeof path,"%s/%s",dir,names[i]);unlink(path);}rmdir(dir);
    puts("Packed download journal, out-of-order ranges, torn-tail resume, and spill passed");
}
