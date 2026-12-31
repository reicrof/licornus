#pragma once
#include <fieldwork/paths.h>

// Keep catalog paths relative. Resolve only at the I/O boundary. The scratch
// buffer is valid for this block, including when the source is already absolute.
static inline const char *lc_asset_file(const char *source, char *scratch) {
    const char *path = fw_asset_file(source, scratch, 4096);
    return path ? path : "";
}
#define LC_FILE(source) lc_asset_file((source), (char[4096]){0})
