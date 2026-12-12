#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/net.h"
#include "../src/scrape.h"

static void no_log(const char *fmt, ...) { (void)fmt; }
void (*net_log)(const char *fmt, ...) = no_log;
static int requests;

char *net_get2_final_on(CURL *worker, const char *url, const char *referer, const char *origin,
                     long *status, size_t *len, char *err, size_t errlen,
                     long timeout_ms, char *final_url, size_t final_cap)
{
    (void)referer; (void)origin; (void)timeout_ms;
    assert(worker);
    requests++;
    if (strstr(url, "blocked")) {
        *status = 0;
        snprintf(err, errlen, "SSL - An invalid SSL record was received");
        return NULL;
    }
    const char *master = "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1000000,CODECS=\"avc1.42E01E\",RESOLUTION=854x480\nstream.m3u8\n";
    if (strstr(url, "small")) master = "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=600000,RESOLUTION=640x360\nsmall.m3u8\n";
    if (strstr(url, "hdonly")) master = "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=3000000,RESOLUTION=1280x720\nhd.m3u8\n";
    *status = 200;
    *len = strlen(master);
    snprintf(final_url, final_cap, "https://working.example/master.m3u8");
    return strdup(master);
}

int main(void)
{
    assert(curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK);
    source_t *sources = calloc(3, sizeof *sources);
    assert(sources);
    for (int i = 0; i < 3; i++) {
        sources[i].subtitle = calloc(2, sizeof *sources[i].subtitle);
        assert(sources[i].subtitle);
        strcpy(sources[i].track, "ssub");
        sources[i].hls = 1;
        strcpy(sources[i].subtitle[0].lang, "en");
        strcpy(sources[i].subtitle[0].file, "https://working.example/en.vtt");
        sources[i].nsubtitle = 1;
    }
    strcpy(sources[0].url, "https://blocked.example/master.m3u8");
    strcpy(sources[1].url, "https://blocked.example/master.m3u8");
    strcpy(sources[2].url, "https://working.example/master.m3u8");
    strcpy(sources[2].subtitle[1].lang, "ger");
    strcpy(sources[2].subtitle[1].label, "German");
    strcpy(sources[2].subtitle[1].file, "https://working.example/de.vtt");
    sources[2].nsubtitle = 2;
    ani_select_subtitles(sources, 3, "de");
    assert(!sources[0].subs_match && sources[2].subs_match);
    assert(strstr(sources[2].subs, "de.vtt"));
    subtitle_track_t langs[24];
    assert(ani_subtitle_languages(sources, 3, langs, 24) == 2);
    assert(!strcmp(langs[1].lang, "de"));
    char err[180];
    int picked = ani_pick(sources, 3, 480, err, sizeof err);
    assert(picked == 2);
    assert(sources[0].height == 0 && sources[1].height == 0);
    assert(sources[2].master && sources[2].height == 480);
    sources[2].height = -3;
    picked = ani_pick(sources, 3, 480, err, sizeof err);
    assert(picked == -1);
    assert(requests == 2); /* the repeated bad URL was checked once */
    ani_sources_free(sources, 3);

    source_t *mirrors = calloc(2, sizeof *mirrors);
    assert(mirrors);
    for (int i = 0; i < 2; i++) {
        strcpy(mirrors[i].track, "ssub");
        strcpy(mirrors[i].provider, "sun");
        strcpy(mirrors[i].referer, "https://ultracloud.cc/");
        strcpy(mirrors[i].origin, "https://ultracloud.cc");
        mirrors[i].subs_match = mirrors[i].hls = 1;
    }
    strcpy(mirrors[0].url, "https://working.example/first.m3u8");
    strcpy(mirrors[1].url, "https://working.example/second.m3u8");
    int before = requests;
    assert(ani_pick(mirrors, 2, 720, err, sizeof err) == 0);
    assert(requests == before + 1 && mirrors[1].height == 0);
    mirrors[0].height = -3;
    assert(ani_pick(mirrors, 2, 720, err, sizeof err) == 1);
    assert(requests == before + 2);
    ani_sources_free(mirrors, 2);
    source_t *low = calloc(3, sizeof *low);
    assert(low);
    for (int i = 0; i < 3; i++) {
        low[i].hls = 1;
        strcpy(low[i].provider, "same");
        strcpy(low[i].track, "sub");
    }
    strcpy(low[0].url, "https://example.test/hdonly");
    strcpy(low[1].url, "https://example.test/sd");
    strcpy(low[2].url, "https://example.test/small");
    before = requests;
    assert(ani_pick(low, 3, 480, err, sizeof err) == 1 && low[1].height == 480);
    assert(low[1].master && requests == before + 2 && !low[2].height);
    low[1].height = -3;
    /* A lower stream still plays if it's the only compatible option. */
    assert(ani_pick(low, 3, 480, err, sizeof err) == 2 && low[2].height == 360);
    low[2].height = -3;
    assert(ani_pick(low, 3, 480, err, sizeof err) == -1);
    ani_sources_free(low, 3);
    curl_global_cleanup();
    puts("source fallback, mirror reuse and subtitle selection: PASS");
    return 0;
}
