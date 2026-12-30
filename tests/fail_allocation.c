/* Linux/glibc test-only preload. No allocator injection enters the product.
 * Match the fixture's unusual size and selected call numbers, delegating all
 * other calls directly to libc (including allocations made by the loader). */
#include <stdlib.h>
#include <stddef.h>
extern void *__libc_calloc(size_t, size_t);
void *calloc(size_t n, size_t size) {
    static unsigned calls;
    const char *target = getenv("LC_TEST_ALLOC_SIZE");
    const char *fail = getenv("LC_TEST_ALLOC_AT");
    if (n == 1 && target && fail && size == strtoul(target, NULL, 10)) {
        unsigned call = __atomic_add_fetch(&calls, 1, __ATOMIC_RELAXED);
        while (*fail) {
            char *end;
            unsigned at = strtoul(fail, &end, 10);
            if (call == at) {
                return NULL;
            }
            if (end == fail || *end != ',') {
                break;
            }
            fail = end + 1;
        }
    }
    return __libc_calloc(n, size);
}
