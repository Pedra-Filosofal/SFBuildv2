/* libFuzzer target: shared cache manifest decoder (sfz_cache_manifest).
   Input = payload after "SF-CACHE-1\0" (11 bytes); checksum is appended so
   malformed manifests reach the count/values/path decoder. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MAX_FUZZ (128u * 1024u)
#define CAP (11u + MAX_FUZZ + 32u)
static unsigned char framed[CAP];
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > MAX_FUZZ) return 0;
    static const char magic[] = "SF-CACHE-1"; /* sizeof == 11, includes NUL */
    memcpy(framed, magic, 11);
    memcpy(framed + 11, data, size);
    size_t n = 11 + size;
    sf_priv_Hash h = sf_priv_hash_init();
    sf_priv_hash_add(&h, framed, n);
    sfz_Digest digest;
    sf_priv_hash_end(&h, digest);
    memcpy(framed + n, digest, 32);
    assert(sf_mkdirs("cache"));
    sfz_Build b = {0};
    b.guard = "guard"; b.cache = "cache";
    sfz_Digest base = {0};
    char *name = sfz_cache_name(&b, base, ".entry"); assert(name);
    FILE *f = fopen(name, "wb"); assert(f);
    assert(fwrite(framed, 1, n + 32, f) == n + 32); assert(!fclose(f));
    sfz_Artifact a = {0};
    (void)sfz_cache_manifest(&b, base, 0, &a);
    free(a.values);
    for (size_t j = 0; j < a.paths.n; j++) free(a.paths.v[j]);
    free(a.paths.v);
    free(name);
    return 0;
}
#ifdef SF_FUZZ_STANDALONE
#include "standalone_driver.h"
#endif
