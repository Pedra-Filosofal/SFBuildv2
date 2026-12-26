/* Deterministic smoke driver for platforms without libFuzzer runtime.
   Build with -DSF_FUZZ_STANDALONE and run in an isolated temporary directory.
   Arguments are optional seed files; then 20,000 deterministic random inputs
   are exercised under ASan/UBSan or plain assertions. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
static uint32_t smoke_rng = 0x9e3779b9u;
static uint32_t smoke_rand(void) {
    uint32_t x = smoke_rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return smoke_rng = x;
}
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    sf_set_log(SF_LOG_QUIET);
    if (argc > 1) {
        sf_chdir(argv[1]);
        for (int i = 2; i < argc; i++) {
            FILE *f = fopen(argv[i], "rb"); if (!f) continue;
            fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
            if (n >= 0 && n <= 4 * 1024 * 1024) {
                unsigned char *b = malloc((size_t)n + 1);
                if (b && fread(b, 1, (size_t)n, f) == (size_t)n) LLVMFuzzerTestOneInput(b, (size_t)n);
                free(b);
            }
            fclose(f);
        }
    }
    unsigned char buf[2048];
    int iterations = 20000;
    const char *override_iterations = getenv("SF_FUZZ_SMOKE_ITERS");
    if (override_iterations) iterations = atoi(override_iterations);
    for (int it = 0; it < iterations; it++) {
        size_t n = smoke_rand() % sizeof buf;
        for (size_t j = 0; j < n; j++) buf[j] = (unsigned char)smoke_rand();
        LLVMFuzzerTestOneInput(buf, n);
    }
    puts("STANDALONE FUZZ SMOKE OK");
    return 0;
}
