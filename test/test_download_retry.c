#include "download_retry.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    for(int i=0;i<3;i++)assert(download_retry_delay(i,0,1,0,0)==10);
    assert(!download_retry_delay(3,0,1,0,0));
    assert(!download_retry_delay(0,1,1,0,0));
    assert(!download_retry_delay(0,0,0,0,0));
    assert(!download_retry_delay(0,0,1,1,0));
    assert(!download_retry_delay(0,0,1,1,301));
    assert(download_retry_delay(0,0,0,1,2)==10);
    assert(download_retry_delay(1,0,0,1,120)==120);
    assert(!download_retry_delay(3,0,0,1,120));
    puts("Bounded automatic retry, cancellation and rate-limit policy passed");
}
