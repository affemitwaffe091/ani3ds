#ifndef DOWNLOAD_INDEX_H
#define DOWNLOAD_INDEX_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>
#define DL_INDEX_MAX 10000
/* A hint, not proof of existence: callers must match sizes against the
 * actual directory listing. The digest binds it to the selected manifest. */
static inline int dl_index_write(FILE *f,const char *digest,const uint32_t *sizes,uint32_t n)
{
    if(!n||n>DL_INDEX_MAX)return -1;
    uint32_t crc=crc32(0,(const unsigned char*)digest,64);
    crc=crc32(crc,(const unsigned char*)&n,sizeof n);
    crc=crc32(crc,(const unsigned char*)sizes,n*sizeof *sizes);
    return fwrite("ADI1",1,4,f)==4&&fwrite(digest,1,64,f)==64&&
        fwrite(&n,4,1,f)==1&&fwrite(sizes,4,n,f)==n&&fwrite(&crc,4,1,f)==1?0:-1;
}
static inline int dl_index_read(FILE *f,const char *digest,uint32_t *sizes,uint32_t n)
{
    char magic[4],id[64];uint32_t count=0,saved=0;
    if(!n||n>DL_INDEX_MAX)return -1;
    memset(sizes,0,n*sizeof *sizes);
    if(fread(magic,1,4,f)!=4||memcmp(magic,"ADI1",4)||fread(id,1,64,f)!=64||
       memcmp(id,digest,64)||fread(&count,4,1,f)!=1||count!=n||
       fread(sizes,4,n,f)!=n||fread(&saved,4,1,f)!=1||fgetc(f)!=EOF||ferror(f))goto fail;
    uint32_t crc=crc32(0,(const unsigned char*)digest,64);
    crc=crc32(crc,(const unsigned char*)&n,sizeof n);
    crc=crc32(crc,(const unsigned char*)sizes,n*sizeof *sizes);
    if(crc==saved)return 0;
fail:
    memset(sizes,0,n*sizeof *sizes);return -1;
}
#endif
