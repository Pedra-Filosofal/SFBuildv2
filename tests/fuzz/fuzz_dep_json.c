/* libFuzzer target: lexical decoder used by MSVC dependency JSON. It exercises
   bounded strings, escapes, UTF-16 surrogate pairs and syntax separators.
   The semantic include resolver is exercised by legacy depfiles/MSVC tests;
   this target focuses on memory safety of the untrusted byte decoder. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* Force an opening quote so every input reaches the string decoder. */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > 128u * 1024u) return 0;
    unsigned char *buf = malloc(size + 1);
    if (!buf) return 0;
    buf[0] = '"';
    if (size) memcpy(buf + 1, data, size);
    sfz_DepJson j = {buf, buf + size + 1};
    char *s = sfz_dep_string(&j);
    free(s);
    /* Also probe numeric/character helpers with independent bounded slices. */
    if (size >= 4) { sfz_DepJson h = {data, data + size}; (void)sfz_dep_hex(&h); }
    if (size) { sfz_DepJson c = {data, data + size}; (void)sfz_dep_char(&c, ':'); }
    free(buf);
    return 0;
}
#ifdef SF_FUZZ_STANDALONE
#include "standalone_driver.h"
#endif
