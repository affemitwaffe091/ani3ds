#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "update.h"
#include "net.h"

#define TAG RELEASES_URL "tag/"
int main(int argc, char **argv)
{
    assert(!release_newer("0.3.3", 302, TAG "v0.3.3"));
    assert(!release_newer("1.0.0", 302, TAG "v0.99.99"));
    assert(!strcmp(release_newer("0.3.3", 302, TAG "v0.3.4"), "0.3.4"));
    assert(!strcmp(release_newer("0.3.9", 302, TAG "v0.3.10"), "0.3.10"));
    assert(!strcmp(release_newer("0.9.9", 307, TAG "0.10.0"), "0.10.0"));
    assert(!strcmp(release_newer("0.9.9", 302, TAG "v1.0.0"), "1.0.0"));
    assert(!release_newer("0.3.3", 302, "https://github.com/other/ani3ds/releases/tag/v1.0.0"));
    assert(!release_newer("0.3.3", 200, TAG "v1.0.0"));
    assert(!release_newer("0.3.3", 404, NULL));
    assert(!release_newer("0.3.3", 302, NULL));
    assert(!release_newer("bad", 302, TAG "v1.0.0"));
    const char *bad[] = { TAG "v1", TAG "v1.2", TAG "v1.0.1-rc1", TAG "v1.0.1/extra",
        TAG "v1.0.0?x", TAG "v1.0.0.1", TAG "v1..2", TAG "v-1.0.0",
        TAG "v99999999999999999.0.0", TAG "v01.0.0", TAG "v1.0.0\n", TAG "v1.0.x" };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        assert(!release_newer("0.3.3", 302, bad[i]));
    char v[RELEASE_VERSION_CAP] = "stale";
    volatile int cancel = 1;
    assert(net_check_update("0.0.0", &cancel, v, sizeof v) < 0 && !*v);
    puts("Release tag, numeric comparison, malformed responses and cancellation passed");
    if (argc > 1) {
        if (net_init(NULL)) return 1;
        cancel = 0;
        for (int i = 1; i < argc; ++i) {
            if (net_check_update(argv[i], &cancel, v, sizeof v)) return 2;
            printf("Installed %s | %s%s\n", argv[i], *v ? "Update available v" : "no notice", v);
        }
        net_exit();
    }
    return 0;
}
