/* Direct wire field decoder boundary probes: sfz_get32/getpath/getpath_reuse
   lengths, overrun, NUL rejection and reusable-buffer growth. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !(SF_BUILD_REDUCTION_MASK & 2)
#error "wire_guards uses the default streaming-wire representation"
#endif
static sfz_Wire make_wire(FILE **owned, const unsigned char *data, size_t n) {
    FILE *f = tmpfile(); assert(f);
    if (n) assert(fwrite(data, 1, n, f) == n);
    rewind(f); *owned = f;
    sfz_Wire w = {0}; w.n = n; w.f = f; w.hash = sf_priv_hash_init();
    return w;
}
static void drop(FILE *f) { assert(!fclose(f)); }
int main(void) {
    static const unsigned char zero_len[4] = {0,0,0,0};
    static const unsigned char too_long[4] = {0x01,0x00,0x01,0x00}; /* 65537 */
    static const unsigned char overrun[4] = {100,0,0,0}; /* w.n=4 -> no payload */
    static const unsigned char nul_path[5] = {1,0,0,0,0};
    static const unsigned char good_path[7] = {3,0,0,0,'a','b','c'};
    FILE *f; sfz_Wire w; char *p;
    /* sfz_get32 insufficient bytes. */
    { unsigned char tiny[2]={1,2}; w=make_wire(&f,tiny,2); uint32_t v=0; assert(!sfz_get32(&w,&v)); drop(f); }
    /* getpath length guards. */
    w=make_wire(&f,zero_len,4); assert(sfz_getpath(&w)==NULL); drop(f);
    w=make_wire(&f,too_long,4); assert(sfz_getpath(&w)==NULL); drop(f);
    w=make_wire(&f,overrun,4); assert(sfz_getpath(&w)==NULL); drop(f);
    w=make_wire(&f,nul_path,5); assert(sfz_getpath(&w)==NULL); drop(f);
    w=make_wire(&f,good_path,7); p=sfz_getpath(&w); assert(p && !strcmp(p,"abc")); free(p); drop(f);
    /* Truncated body after a nominal length one: streaming read fails cleanly. */
    { unsigned char trunc[4]={1,0,0,0}; w=make_wire(&f,trunc,4);
      w.n=5; /* claims one body byte while file has only the 4-byte length */
      assert(sfz_getpath(&w)==NULL); drop(f); }
    /* getpath_reuse guards and buffer growth (cap 0 -> 64 -> covers large path). */
    char *buf=NULL; size_t cap=0;
    w=make_wire(&f,zero_len,4); assert(sfz_getpath_reuse(&w,&buf,&cap)==NULL); drop(f);
    w=make_wire(&f,too_long,4); assert(sfz_getpath_reuse(&w,&buf,&cap)==NULL); drop(f);
    w=make_wire(&f,overrun,4); assert(sfz_getpath_reuse(&w,&buf,&cap)==NULL); drop(f);
    w=make_wire(&f,nul_path,5); assert(sfz_getpath_reuse(&w,&buf,&cap)==NULL); drop(f);
    w=make_wire(&f,good_path,7); p=sfz_getpath_reuse(&w,&buf,&cap); assert(p && !strcmp(p,"abc")); drop(f);
    /* Existing capacity path and geometric growth to a large but valid length. */
    w=make_wire(&f,good_path,7); p=sfz_getpath_reuse(&w,&buf,&cap); assert(p && !strcmp(p,"abc")); drop(f);
    unsigned char large[4+65]; memset(large,0,4); large[0]=65; memset(large+4,'z',65);
    w=make_wire(&f,large,sizeof large); p=sfz_getpath_reuse(&w,&buf,&cap); assert(p && strlen(p)==65); drop(f);
    free(buf);
    puts("WIRE GUARDS OK");
    return 0;
}
