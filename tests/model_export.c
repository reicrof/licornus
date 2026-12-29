#include "model_export.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>

int main(int argc, char **argv) {
    assert(argc >= 4);
    ModelFile f = {0}, stale = {0};
    char msg[256] = {0};
    for (int k = 3; k < argc; k++) {
        assert(model_open(&f, argv[1], argv[2], msg, sizeof msg));
        const char *leaf = strrchr(argv[k], '/');
        char name[48];
        snprintf(name, sizeof name, "%s", leaf ? leaf + 1 : argv[k]);
        *strrchr(name, '.') = 0;
        Clip c;
        assert(clip_load(&c, "test", name, argv[k]));
        assert(!model_contains(&f, name));
        assert(model_open(&stale, argv[1], argv[2], msg, sizeof msg));
        if (!model_merge(&f, &c, name, msg, sizeof msg)) {
            fprintf(stderr, "%s\n", msg);
            return 1;
        }
        assert(model_contains(&f, name) && f.count == k - 2);
        puts(msg);
        assert(!model_merge(&stale, &c, name, msg, sizeof msg));
        assert(strstr(msg, "changed on disk"));
        assert(!model_merge(&f, &c, name, msg, sizeof msg));
        if (k == argc - 1) {
            strcpy(c.tracks[0].parent, "Wrong");
            assert(!model_merge(&f, &c, "invalid", msg, sizeof msg));
            assert(strstr(msg, "parent"));
        }
        free(c.tracks);
    }
    model_close(&stale);
    model_close(&f);
    return 0;
}
