#ifndef ANI3DS_DOWNLOAD_PACK_H
#define ANI3DS_DOWNLOAD_PACK_H
#include <stdint.h>
#include <stdio.h>
#define PACK_MAX_SEGMENTS 10000
#define PACK_LIMIT 0x7f000000u
#define PACK_RESOURCE_LIMIT (64u*1024*1024)
typedef struct { uint32_t offset,size; } pack_entry;
typedef struct {
    FILE *media[2],*index;
    pack_entry *entry;
    uint32_t n,video_end,end[2],count,total;
    int bad;
    const char *error_op;
    int error_no;
    uint32_t error_id;
} download_pack;
/* Journal records are written only after the media write has succeeded.
 * A torn final record or unjournaled tail is ignored on recovery. */
int pack_open(download_pack *p,const char *dir,const char *digest,uint32_t n,uint32_t video_end,int create,int writable);
int pack_append(download_pack *p,uint32_t id,const void *data,FILE *spill,uint32_t size);
int pack_close(download_pack *p);
char *pack_playlist(const download_pack *p,const char *dir,const char *text,uint32_t start,uint32_t end);
int pack_complete(const char *dir,uint32_t n,uint64_t total);
#endif
