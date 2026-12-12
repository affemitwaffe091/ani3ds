#include "aniskip.h"
#include "panel_input.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#define OP "{\"skipType\":\"op\",\"interval\":{\"startTime\":1.039,\"endTime\":91.039},\"episodeLength\":1377.312}"
#define ED "{\"skipType\":\"ed\",\"interval\":{\"startTime\":1284,\"endTime\":1377},\"episodeLength\":1377}"
#define BOTH "{\"found\":true,\"results\":[" ED "," OP "]}"

int main(void)
{
    char url[180];
    assert(skip_url(url,sizeof url,"1535","1"));
    assert(strstr(url,"/1535/1?types%5B%5D=op&types%5B%5D=ed&episodeLength=0"));
    assert(!skip_url(url,sizeof url,"","1"));
    assert(!skip_url(url,sizeof url,"1535","1.5"));
    assert(!skip_url(url,sizeof url,"1535","0"));
    assert(!skip_url(url,sizeof url,"21/1","2"));
    assert(!skip_url(url,5,"21","1"));
    skip_track t;
    skip_parse(&t,BOTH);
    assert(skip_visible(&t,SKIP_OP,1377) && skip_visible(&t,SKIP_ED,1377));
    assert(!skip_visible(&t,SKIP_ED,0) && !skip_visible(&t,SKIP_OP,1440));
    assert(skip_target(&t,15,1440)<0 && skip_target(&t,1,1377)<0);
    assert(fabs(skip_target(&t,1.04,1377)-91.039)<1e-6);
    assert(skip_target(&t,86,1377)<0 && skip_target(&t,25,1377)<0);
    assert(skip_target(&t,1284,1377)==1376 && skip_target(&t,1370,1377)<0);
    skip_parse(&t,BOTH);
    assert(skip_target(&t,90,1377)<0 && skip_target(&t,1283.9,1377)<0);
    skip_parse(&t,"{\"found\":true,\"results\":[" ED "]}");
    assert(!skip_visible(&t,SKIP_OP,1377) && skip_target(&t,1287,1377)==1376);
    const char *bad[]={NULL,"", "not json", "{\"found\":false,\"results\":[" OP "]}",
        "{\"found\":true,\"results\":[{\"skipType\":\"op\",\"interval\":{\"startTime\":20,\"endTime\":2},\"episodeLength\":1377}]}",
        "{\"found\":true,\"results\":[" OP ",{\"skipType\":\"ed\",\"interval\":{\"startTime\":20,\"endTime\":120},\"episodeLength\":1377}]}",
        "{\"found\":true,\"results\":[{\"skipType\":\"op\",\"interval\":{\"startTime\":-1,\"endTime\":120},\"episodeLength\":1377}]}"};
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++){
        skip_parse(&t,bad[i]);
        assert(!t.used && !skip_visible(&t,0,1377) && !skip_visible(&t,1,1377));
    }
    panel_drag d={0}; double seek=-1;
    assert(panel_event(&d,1,1,219,16,0,1377,&seek)==PANEL_SKIP);
    assert(panel_event(&d,0,1,219,16,0,1377,&seek)==PANEL_NONE);
    assert(panel_event(&d,1,1,219,16,1,1377,&seek)==PANEL_WAKE);
    assert(panel_event(&d,1,1,219,57,0,1377,&seek)==PANEL_NONE && d.dragging);
    assert(panel_event(&d,0,1,220,16,0,1377,&seek)==PANEL_NONE && d.dragging);
    puts("AniSkip IDs, intervals, runtime mismatch, keyframe guard and touch checks passed");
}
