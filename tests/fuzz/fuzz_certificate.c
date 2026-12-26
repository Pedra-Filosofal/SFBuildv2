/* libFuzzer target: certificate semantic parser. Input = payload after the
   17-byte magic (string plus NUL); checksum is recomputed so mutations reach
   the count/claim/path decoder instead of dying at integrity verification. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MAX_FUZZ (256u * 1024u)
#define CAP (17u + MAX_FUZZ + 32u)
static unsigned char framed[CAP];
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > MAX_FUZZ) return 0;
    static const char magic[] = "SF-CERTIFICATE-1";
    memcpy(framed, magic, 17); /* includes the terminating NUL in the wire */
    memcpy(framed + 17, data, size);
    size_t n = 17 + size;
    sf_priv_Hash h = sf_priv_hash_init();
    sf_priv_hash_add(&h, framed, n);
    sfz_Digest digest;
    sf_priv_hash_end(&h, digest);
    memcpy(framed + n, digest, 32);
    FILE *f = fopen("fuzz-cert.bin", "wb"); assert(f);
    assert(fwrite(framed, 1, n + 32, f) == n + 32); assert(!fclose(f));
    SF_Certificate *c = NULL;
    bool ok = sf_certificate_load("fuzz-cert.bin", &c);
    if (ok) { assert(c); sf_certificate_free(c); } else assert(!c);
    return 0;
}
#ifdef SF_FUZZ_STANDALONE
#include "standalone_driver.h"
#endif
