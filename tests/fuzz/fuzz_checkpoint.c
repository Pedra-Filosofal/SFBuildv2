/* libFuzzer target: full checkpoint semantic decoder/migration path through
   public read-only plan. Input = entire checkpoint payload (magic included),
   checksum recomputed so mutations reach counts/inventory/groups/evidence.
   Corpus includes a current A checkpoint and a legacy version-8 checkpoint. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include "fuzz_build_silent.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MAX_FUZZ (256u * 1024u)
static unsigned char framed[MAX_FUZZ + 32u];
static bool ready;
static void text(const char *p, const char *s) {
    FILE *f=fopen(p,"wb"); assert(f && fputs(s,f)>=0 && !fclose(f));
}
static void setup(void) {
    if (ready) return;
    assert(sf_mkdirs("src")); assert(sf_mkdirs("out"));
    text("src/in", "I"); text("out/p", "O");
    ready=true;
}
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > MAX_FUZZ || size < 4) return 0;
    setup();
    memcpy(framed, data, size);
    sf_priv_Hash h=sf_priv_hash_init(); sf_priv_hash_add(&h, framed, size);
    sfz_Digest digest; sf_priv_hash_end(&h, digest); memcpy(framed + size, digest, 32);
    FILE *f=fopen("state","wb"); assert(f); assert(fwrite(framed,1,size+32,f)==size+32 && !fclose(f));
#ifdef _WIN32
    char *argv[]={(char *)"cmd.exe",NULL};
#else
    char *argv[]={(char *)"/bin/true",NULL};
#endif
    const char *in[]={"src/in"}, *out[]={"out/p"};
    SF_Step step={argv,in,1,out,1,NULL};
    SF_Profile p={"src","state",&step,1,1};
    (void)fuzz_build_silent(&p,(SF_Options){.plan=true});
    return 0;
}
#ifdef SF_FUZZ_STANDALONE
#include "standalone_driver.h"
#endif
