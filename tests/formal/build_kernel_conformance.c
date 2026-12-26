/* Direct conformance of the real sfz_* decision kernels to BuildKernel.lean.
   Prints canonical lines consumed by run_build_kernel_conformance.py. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const char *reason_name(SF_Reason r) {
    switch (r) {
    case SF_REASON_MISSING: return "missing";
    case SF_REASON_STALE: return "stale";
    case SF_REASON_CHANGED: return "changed";
    case SF_REASON_MATCH: return "match";
    default: return "other";
    }
}
static void print_reuse(void) {
    for (int complete=0; complete<2; complete++)
    for (int stale=0; stale<2; stale++)
    for (int actionEq=0; actionEq<2; actionEq++)
    for (int resultEq=0; resultEq<2; resultEq++) {
        sfz_Task t = {0};
        if (!actionEq) t.action[0] = 1;
        if (!resultEq) t.result[0] = 1;
        SF_Reason r = sfz_reuse_reason(&t, complete != 0, stale != 0);
        bool reuse = r == SF_REASON_MATCH; /* actual dirty/reuse decision uses reason == MATCH */
        printf("REUSE %d %d %d %d %s %d\n", complete, stale, actionEq, resultEq, reason_name(r), reuse ? 1 : 0);
    }
}
typedef struct { int stamp, digest, present; } Sample;
static void set_file(sfz_File *f, Sample s, bool bytes, unsigned char content[32]) {
    memset(f, 0, sizeof *f);
    f->stamp[0] = (unsigned char)s.stamp;
    f->bytes = bytes;
    f->present = s.present ? SF_REUSED : SF_PENDING;
#if SF_BUILD_SEARCH_MASK & 2
    memset(content, 0, 32);
    content[0] = (unsigned char)s.digest;
    f->content = content;
    f->need_content = true;
#else
    (void)content;
    f->value[0] = (unsigned char)s.digest;
#endif
}
static bool c_equal(const sfz_Build *b, const sfz_File *a, const sfz_File *c) {
    const unsigned char *x = sfz_input_value(b, 0, 0, a);
    const unsigned char *y = sfz_input_value(b, 0, 0, c);
    return sfz_same(x, y);
}
static void print_projection(const char *name, const sfz_Build *b, bool bytes) {
    static const int vals[3] = {0,1,2};
    for (int sa_i=0; sa_i<3; sa_i++) for (int da_i=0; da_i<3; da_i++) for (int pa=0; pa<2; pa++) {
        int stampA=vals[sa_i], digestA=vals[da_i], presentA=pa;
        for (int sb_i=0; sb_i<3; sb_i++) for (int db_i=0; db_i<3; db_i++) for (int pb=0; pb<2; pb++) {
            int stampB=vals[sb_i], digestB=vals[db_i], presentB=pb;
            sfz_File a, c; unsigned char ca[32], cc[32];
            set_file(&a, (Sample){stampA,digestA,presentA}, bytes, ca);
            set_file(&c, (Sample){stampB,digestB,presentB}, bytes, cc);
            printf("PROJ %s %d %d %d %d %d %d %d\n", name,
                   stampA,digestA,presentA,stampB,digestB,presentB,c_equal(b,&a,&c) ? 1:0);
        }
    }
}
int main(void) {
    print_reuse();
    static const SF_Projection row_content[] = {SF_CONTENT};
    static const SF_Projection row_stamp[] = {SF_STAMP};
    static const SF_Projection row_exists[] = {SF_EXISTS};
    static const SF_Projection *rows_content[] = {row_content};
    static const SF_Projection *rows_stamp[] = {row_stamp};
    static const SF_Projection *rows_exists[] = {row_exists};
    sfz_Build b = {0};
    b.o.projection = rows_content; print_projection("content", &b, false);
    b.o.projection = rows_stamp; print_projection("stamp", &b, false);
    b.o.projection = rows_exists; print_projection("exists", &b, false);
    b.o.projection = NULL; print_projection("default_bytes", &b, true);
    b.o.projection = NULL; print_projection("default_nonbytes", &b, false);
    return 0;
}
