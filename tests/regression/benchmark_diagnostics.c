/* SF-006 microbenchmark: current and historical component indexing. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now_cpu(void) { return (double)clock() / CLOCKS_PER_SEC; }
int main(void) {
    static const size_t sizes[] = {2000, 4000, 8000, 16000, 32000, 64000};
    for (size_t z = 0; z < sizeof sizes / sizeof *sizes; z++) {
        size_t n = sizes[z];
        sfz_Task t = {0};
        double a = now_cpu();
        for (size_t i = 0; i < n; i++) {
            sfz_Digest d = {0}; d[0] = (unsigned char)i; d[31] = (unsigned char)(i >> 8);
            sfz_comp_put(&t, SF_COORD_INPUT, (uint32_t)i, SF_CONTENT, d);
        }
        double b = now_cpu();
        for (size_t i = 0; i < n; i++) {
            const sfz_Comp *c = sfz_comp_find(&t, false, SF_COORD_INPUT, (uint32_t)i);
            assert(c && c->index == (uint32_t)i);
        }
        double ctime = now_cpu();
        /* Historical array as loaded from checkpoint: one index build, then
           all explain lookups are constant. */
        sfz_Comp *old = sf_priv_mem(NULL, n * sizeof *old);
        memcpy(old, t.cur_comp, n * sizeof *old);
        sfz_Task h = {0};
        h.old_comp = old; h.nold = n;
        sfz_comp_make_index(old, n, &h.old_index, &h.old_slots);
        double d = now_cpu();
        for (size_t i = 0; i < n; i++) {
            const sfz_Comp *c = sfz_comp_find(&h, true, SF_COORD_INPUT, (uint32_t)i);
            assert(c && c->index == (uint32_t)i);
        }
        double e = now_cpu();
        /* Updating the last entry must replace it and leave the first intact. */
        sfz_Digest changed = {0}; changed[0] = 0xAA; changed[31] = 0x55;
        sfz_comp_put(&t, SF_COORD_INPUT, (uint32_t)(n - 1), SF_CONTENT, changed);
        const sfz_Comp *last = sfz_comp_find(&t, false, SF_COORD_INPUT, (uint32_t)(n - 1));
        assert(last && last->index == (uint32_t)(n - 1) && !memcmp(last->digest, changed, 32));
        const sfz_Comp *first = sfz_comp_find(&t, false, SF_COORD_INPUT, 0);
        assert(first && first->index == 0 && first->digest[0] == 0);
        printf("{\"entries\":%zu,\"insert_ms\":%.3f,\"current_lookup_ms\":%.3f,"
               "\"old_index_build_ms\":%.3f,\"old_lookup_ms\":%.3f}\n",
               n, (b-a)*1000, (ctime-b)*1000, (d-ctime)*1000, (e-d)*1000);
        free(t.cur_comp); free(t.comp_index); free(old); free(h.old_index);
    }
    return 0;
}
