#ifndef SUBDL_H
#define SUBDL_H
#include <stddef.h>

/* Find and download one unpacked SubDL subtitle for an episode. Caller frees returned text. */
char *subdl_fetch(const char *title, const char *episode, const char *language,
                  const char *api_key, char *err, size_t errlen);
#endif
