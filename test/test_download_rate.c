#include "download_rate.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    download_rate r={0};
    assert(download_rate_sample(&r,1000,40000000)==0);
    for(unsigned i=1;i<=8;i++)
        assert(download_rate_sample(&r,1000+i*500,40000000+i*500000)==1000000);
    for(unsigned i=1;i<=4;i++)
        assert(download_rate_sample(&r,5000+i*500,44000000)==1000000-i*250000);
    assert(download_rate_sample(&r,7500,20000000)==0);
    assert(download_rate_sample(&r,8000,20500000)==1000000);
    assert(download_rate_sample(&r,8000,21000000)==0);
    assert(download_rate_sample(&r,8001,UINT32_MAX)==UINT32_MAX);
    puts("Smoothed download rate, cached bytes, stalls and counter reset passed");
    return 0;
}
