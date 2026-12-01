#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"
#include "subdl.h"

static int searches, downloads, wrong_episode, bad_host;
static char last_url[2048], last_download[1024];

char *net_get_private(const char *url, long *status, size_t *len, char *err, size_t errlen)
{
    (void)err;
    (void)errlen;
    (void)err;
    (void)errlen;
    if (strstr(url, "api.subdl.com/api/v1/subtitles?")) {
        searches++;
        snprintf(last_url, sizeof last_url, "%s", url);
        const char *response;
        if (wrong_episode)
            response = "{\"status\":true,\"subtitles\":[{\"language\":\"Spanish\",\"unpack_files\":[{\"episode\":4,\"url\":\"/subtitle/episode-4.srt\"}]}]}";
        else if (bad_host)
            response = "{\"status\":true,\"subtitles\":[{\"language\":\"Spanish\",\"unpack_files\":[{\"episode\":3,\"url\":\"https://other.example/episode-3.srt\"}]}]}";
        else
            response = "{\"status\":true,\"subtitles\":[{\"language\":\"Spanish\",\"unpack_files\":[{\"episode\":3,\"url\":\"/subtitle/episode-3.srt\"}]}]}";
        *status = 200;
        if (len) *len = strlen(response);
        return strdup(response);
    }
    downloads++;
    snprintf(last_download, sizeof last_download, "%s", url);
    const char *response = "1\n00:00:01,000 --> 00:00:02,000\nHola\n";
    *status = 200;
    if (len) *len = strlen(response);
    return strdup(response);
}

int main(void)
{
    char err[160];
    char *text = subdl_fetch("Anime & Name", "3", "es", "test_key", err, sizeof err);
    assert(text && strstr(text, "Hola"));
    assert(strstr(last_url, "api.subdl.com/api/v1/subtitles?"));
    assert(strstr(last_url, "api_key=test_key"));
    assert(strstr(last_url, "film_name=Anime%20%26%20Name"));
    assert(strstr(last_url, "type=tv&episode_number=3&languages=ES&unpack=1"));
    assert(!strcmp(last_download, "https://dl.subdl.com/subtitle/episode-3.srt"));
    assert(searches == 1 && downloads == 1);
    free(text);

    wrong_episode = 1;
    text = subdl_fetch("Anime", "3", "es", "test_key", err, sizeof err);
    assert(!text && strstr(err, "No matching"));
    assert(searches == 2 && downloads == 1);

    wrong_episode = 0;
    bad_host = 1;
    text = subdl_fetch("Anime", "3", "es", "test_key", err, sizeof err);
    assert(!text && strstr(err, "No matching"));
    assert(searches == 3 && downloads == 1);

    text = subdl_fetch("Anime", "3", "es", "", err, sizeof err);
    assert(!text && strstr(err, "API key"));
    assert(searches == 3);
    puts("SubDL tests passed");
    return 0;
}
