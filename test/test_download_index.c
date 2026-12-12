#include "download_index.h"
#include <assert.h>
int main(void)
{
    char digest[65];memset(digest,'a',64);digest[64]=0;
    uint32_t sizes[]={0,188*10,0,188*20},out[4];
    FILE *f=tmpfile();assert(f);
    assert(!dl_index_write(f,digest,sizes,4));rewind(f);
    assert(!dl_index_read(f,digest,out,4));assert(!memcmp(sizes,out,sizeof sizes));
    rewind(f);digest[0]='b';assert(dl_index_read(f,digest,out,4));assert(!out[1]);
    digest[0]='a';rewind(f);assert(!fseek(f,76,SEEK_SET));fputc(42,f);rewind(f);
    assert(dl_index_read(f,digest,out,4));assert(!out[3]);fclose(f);
    puts("Download resume index identity, size and corruption checks passed");
}
