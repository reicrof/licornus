#pragma once
// Native games import services at the single LC_GAME entry point.
// Compile one entry translation unit per package, including private headers.
#define LC_RUNTIME_VERSION 1
struct LcRuntime {
    unsigned version, size;
#define LC_SERVICE(ret, name, params, args) ret(*name) params;
#define LC_VOID LC_SERVICE
#include "runtime.def"
#undef LC_SERVICE
#undef LC_VOID
};

#ifdef LC_PACKAGE
static const LcRuntime *lc_services;
#define LC_SERVICE(ret, name, params, args)                                                                \
    static inline ret name params { return lc_services->name args; }
#define LC_VOID(ret, name, params, args)                                                                   \
    static inline void name params { lc_services->name args; }
#else
extern const LcRuntime lc_runtime_v1;
#define LC_SERVICE(ret, name, params, args) ret name params;
#define LC_VOID LC_SERVICE
#endif
#include "runtime.def"
#undef LC_SERVICE
#undef LC_VOID

static inline bool lc_connect(const LcHost *host) {
    if (!host || host->api != LC_API || host->size < sizeof *host || host->sceneSize < sizeof(LcScene) ||
        host->roundSize < sizeof(LcRound)) {
        return false;
    }
    const LcRuntime *rt = host->runtime;
    if (!rt || rt->version != LC_RUNTIME_VERSION || rt->size < sizeof *rt) {
        return false;
    }
#define LC_SERVICE(ret, name, params, args)                                                                \
    if (!rt->name)                                                                                         \
        return false;
#define LC_VOID LC_SERVICE
#include "runtime.def"
#undef LC_SERVICE
#undef LC_VOID
#ifdef LC_PACKAGE
    lc_services = rt;
#endif
    return true;
}
