/* Generate small valid wire payload seeds (magic and checksum removed) for the
   certificate and cache-manifest libFuzzer targets. Run from an empty directory. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); assert(f); assert(!fseek(f, 0, SEEK_END));
    long sz = ftell(f); assert(sz >= 0); rewind(f);
    unsigned char *b = malloc((size_t)sz + 1); assert(b && fread(b, 1, (size_t)sz, f) == (size_t)sz);
    assert(!fclose(f)); *n = (size_t)sz; return b;
}
static void spit(const char *p, const unsigned char *b, size_t n) {
    FILE *f = fopen(p, "wb"); assert(f && fwrite(b, 1, n, f) == n && !fclose(f));
}
int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "copy")) {
        size_t n; unsigned char *b = slurp(argv[2], &n); spit(argv[3], b, n); free(b); return 0;
    }
    sf_set_log(SF_LOG_QUIET);
    assert(sf_mkdirs("seed/src")); assert(sf_chdir("seed"));
    { FILE *f=fopen("src/in","wb"); assert(f && fputc('F',f)!=EOF && !fclose(f)); }
    char *cmd[] = {argv[0], "copy", "src/in", "out/p", NULL};
    const char *in[] = {"src/in"}; const char *out[] = {"out/p"};
    SF_Step st = {cmd, in, 1, out, 1, NULL};
    SF_Profile p = {"src", "state", &st, 1, 1};
    SF_Options o = {.cache = true, .cache_dir = "cache", .bytes = out, .nbytes = 1};
    assert(sf_build(&p, o) == SF_EXECUTED);
    SF_Certificate *cert = NULL; SF_Result r = sf_certify(&p, o, &cert);
    assert(r != SF_ERROR && cert && sf_certificate_save(cert, "cert.bin")); sf_certificate_free(cert);
    size_t n; unsigned char *b = slurp("cert.bin", &n);
    assert(n > 17 + 32); const size_t magic = sizeof "SF-CERTIFICATE-1";
    spit("cert_payload.bin", b + magic, n - magic - 32); free(b);
    SF_Paths paths = {0}; assert(sf_sources("cache", ".entry", false, &paths) && paths.n >= 1);
    b = slurp(paths.v[0], &n); assert(n > 11 + 32);
    assert(!memcmp(b, "SF-CACHE-1", 11)); spit("cache_payload.bin", b + 11, n - 11 - 32); free(b);
    sf_paths_free(&paths);
    /* Full current checkpoint payload (magic included, checksum stripped). */
    b = slurp("state", &n); assert(n > 32);
    spit("checkpoint_payload.bin", b, n - 32); free(b);
    /* Legacy version 8 (aggregate inventory only, no coordinate records). */
    FILE *legacy = fopen("checkpoint8.bin", "wb"); assert(legacy);
    sfz_Writer lw = {.f=legacy, .h=sf_priv_hash_init(), .ok=true};
    sfz_Digest zero = {0}, fake_action = {1}, fake_result = {2};
    sfz_write(&lw, "SF-PROFILE-8", 13); sfz_write32(&lw, 0); sfz_write32(&lw, 0);
    sfz_write32(&lw, 1); sfz_write(&lw, zero, 32); sfz_write(&lw, fake_action, 32);
    sfz_write(&lw, fake_result, 32); sfz_write32(&lw, 0);
    assert(sfz_writer_done(&lw) && !fclose(legacy));
    b = slurp("checkpoint8.bin", &n); assert(n > 32);
    spit("checkpoint8_payload.bin", b, n - 32); free(b);
    puts("WIRE SEEDS OK"); return 0;
}
