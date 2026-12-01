#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include "js.h"
#include "net.h"
#include "subdl.h"

#define SUBDL_API "https://api.subdl.com/api/v1/subtitles"
#define SUBDL_FILES "https://dl.subdl.com"

static void set_err(char *err, size_t cap, const char *msg)
{
    if (err && cap) snprintf(err, cap, "%s", msg);
}

static int encode(const char *in, char *out, size_t cap)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t n = 0;
    for (; *in; in++) {
        unsigned char c = (unsigned char)*in;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            if (n + 1 >= cap) return 0;
            out[n++] = c;
        } else {
            if (n + 3 >= cap) return 0;
            out[n++] = '%';
            out[n++] = hex[c >> 4];
            out[n++] = hex[c & 15];
        }
    }
    out[n] = 0;
    return 1;
}

static int episode_number(const jval *v, double *out)
{
    const char *s = js_raw(v);
    if (!s || !s[0]) return 0;
    char *end;
    double n = strtod(s, &end);
    if (*end || n < 0) return 0;
    *out = n;
    return 1;
}

static int episode_matches(const jval *v, double wanted)
{
    if (!v || js_type(v) == J_NULL) return 0;
    double got;
    return episode_number(v, &got) && fabs(got - wanted) < 0.0001;
}

static int language_matches(const jval *v, const char *wanted)
{
    const char *s = js_str(v);
    if (!s || !s[0]) return 1;   /* API query already restricts languages */
    if (!strcmp(wanted, "es")) {
        return !strcasecmp(s, "es") || !strncasecmp(s, "es-", 3) ||
               !strncasecmp(s, "es_", 3) || !strcasecmp(s, "spa") ||
               !strncasecmp(s, "spanish", 7) || !strncasecmp(s, "español", 8) ||
               !strncasecmp(s, "espanol", 7);
    }
    return !strcasecmp(s, "en") || !strncasecmp(s, "en-", 3) ||
           !strncasecmp(s, "en_", 3) || !strcasecmp(s, "eng") ||
           !strncasecmp(s, "english", 7);
}

static const jval *episode_field(const jval *v)
{
    const jval *n = js_get(v, "episode");
    return n ? n : js_get(v, "episode_number");
}

static int supported_subtitle_url(const char *raw, char *out, size_t cap)
{
    const char *path = raw;
    if (!raw || !raw[0]) return 0;
    if (!strncmp(raw, "https://dl.subdl.com/", 21)) path = raw + 20;
    else if (raw[0] != '/' || raw[1] == '/') return 0;
    if (strstr(path, "..") || strchr(path, '\\')) return 0;
    const char *ext = strrchr(path, '.');
    if (!ext) return 0;
    const char *end = strpbrk(ext, "?#");
    size_t extlen = end ? (size_t)(end - ext) : strlen(ext);
    if (extlen != 4 || (strncasecmp(ext, ".srt", 4) &&
                        strncasecmp(ext, ".vtt", 4) && strncasecmp(ext, ".ass", 4))) return 0;
    int n = snprintf(out, cap, "%s%s", SUBDL_FILES, path);
    return n > 0 && (size_t)n < cap;
}

static int select_file(const jdoc *doc, double wanted_ep, const char *language,
                       char *url, size_t urlcap)
{
    const jval *entries = js_find(doc, "subtitles", NULL);
    for (const jslot *s = js_first(entries); s; s = js_next(s)) {
        const jval *entry = js_val(s);
        const jval *entry_ep = episode_field(entry);
        const jval *entry_lang = js_get(entry, "language");
        if (!language_matches(entry_lang, language)) continue;
        const jval *files = js_get(entry, "unpack_files");
        for (const jslot *f = js_first(files); f; f = js_next(f)) {
            const jval *file = js_val(f);
            const jval *file_ep = episode_field(file);
            const jval *file_lang = js_get(file, "language");
            if (file_ep && !episode_matches(file_ep, wanted_ep)) continue;
            if (!file_ep && !episode_matches(entry_ep, wanted_ep)) continue;
            if (!language_matches(file_lang, language)) continue;
            if (supported_subtitle_url(js_str(js_get(file, "url")), url, urlcap)) return 1;
        }
        /* A direct subtitle is safe to use only when the API identifies its episode. */
        if (episode_matches(entry_ep, wanted_ep) &&
            supported_subtitle_url(js_str(js_get(entry, "url")), url, urlcap)) return 1;
    }
    return 0;
}

char *subdl_fetch(const char *title, const char *episode, const char *language,
                  const char *api_key, char *err, size_t errlen)
{
    if (!api_key || !api_key[0]) {
        set_err(err, errlen, "Set a SubDL API key in Settings");
        return NULL;
    }
    if (!title || !title[0] || !episode || !episode[0] || !language ||
        (strcmp(language, "en") && strcmp(language, "es"))) {
        set_err(err, errlen, "Invalid SubDL search");
        return NULL;
    }
    for (const char *p = episode; *p; p++)
        if ((*p < '0' || *p > '9') && *p != '.') {
            set_err(err, errlen, "Unsupported episode number for SubDL");
            return NULL;
        }
    char *ep_end;
    double wanted_ep = strtod(episode, &ep_end);
    if (ep_end == episode || *ep_end || wanted_ep < 0) {
        set_err(err, errlen, "Unsupported episode number for SubDL");
        return NULL;
    }
    for (const char *p = api_key; *p; p++)
        if ((unsigned char)*p < 0x21 || (unsigned char)*p > 0x7e) {
            set_err(err, errlen, "Invalid SubDL API key");
            return NULL;
        }

    char q[600], key[256], url[1280], request_err[160];
    if (!encode(title, q, sizeof q) || !encode(api_key, key, sizeof key)) {
        set_err(err, errlen, "SubDL search query is too long");
        return NULL;
    }
    int n = snprintf(url, sizeof url,
                     "%s?api_key=%s&film_name=%s&type=tv&episode_number=%s&languages=%s&unpack=1&subs_per_page=30",
                     SUBDL_API, key, q, episode, !strcmp(language, "es") ? "ES" : "EN");
    if (n < 0 || (size_t)n >= sizeof url) {
        set_err(err, errlen, "SubDL search query is too long");
        return NULL;
    }
    long status;
    char *body = net_get_private(url, &status, NULL, request_err, sizeof request_err);
    if (!body) {
        if (err && errlen) snprintf(err, errlen, "SubDL search failed: %.100s", request_err);
        return NULL;
    }
    if (status < 200 || status >= 300) {
        free(body);
        if (err && errlen) snprintf(err, errlen, "SubDL search returned HTTP %ld", status);
        return NULL;
    }
    jdoc *doc = js_parse(body);
    free(body);
    if (!doc) {
        set_err(err, errlen, "Invalid SubDL search response");
        return NULL;
    }
    const jval *api_status = js_find(doc, "status", NULL);
    if (api_status && !js_true(api_status)) {
        js_free(doc);
        set_err(err, errlen, "SubDL rejected the API key or search");
        return NULL;
    }
    char file_url[1024] = "";
    if (!select_file(doc, wanted_ep, language, file_url, sizeof file_url)) {
        js_free(doc);
        set_err(err, errlen, "No matching unpacked SubDL subtitle was found");
        return NULL;
    }
    js_free(doc);

    body = net_get_private(file_url, &status, NULL, request_err, sizeof request_err);
    if (!body) {
        if (err && errlen) snprintf(err, errlen, "SubDL subtitle download failed: %.100s", request_err);
        return NULL;
    }
    if (status < 200 || status >= 300) {
        free(body);
        if (err && errlen) snprintf(err, errlen, "SubDL subtitle download returned HTTP %ld", status);
        return NULL;
    }
    return body;
}
