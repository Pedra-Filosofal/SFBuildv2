/* libFuzzer target: complete GCC/Clang depfile parser through public sf_build.
   Env SF_FUZZ_HELPER points to payload_helper; run in an isolated writable cwd.
   Payload is used as the transient depfile content and as the task output. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include "fuzz_build_silent.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MAX_FUZZ 65536u
static bool ready;
static void text(const char *path, const char *s) {
    FILE *f=fopen(path,"wb"); assert(f && fputs(s,f)>=0 && !fclose(f));
}
static void setup(void) {
    if (ready) return;
    assert(sf_mkdirs("src")); assert(sf_mkdirs("out"));
    text("src/in", "I"); text("src/h", "H"); text("src/h file", "S"); text("h", "R"); text("a", "A");
    ready=true;
}
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > MAX_FUZZ) return 0;
    setup();
    const char *helper=getenv("SF_FUZZ_HELPER"); if (!helper || !*helper) return 0;
    FILE *f=fopen("payload.bin","wb"); assert(f); assert(fwrite(data,1,size,f)==size && !fclose(f));
    remove("state"); remove("out/p"); remove("deps.sf-tmp.d"); remove("deps.sf-tmp.msvc.json");
    char *argv[]={(char *)helper,"gcc","payload.bin",NULL};
    const char *in[]={"src/in"}, *out[]={"out/p"};
    SF_Step step={argv,in,1,out,1,"deps.sf-tmp.d"};
    SF_Profile p={"src","state",&step,1,1};
    (void)fuzz_build_silent(&p,(SF_Options){0});
    return 0;
}
#ifdef SF_FUZZ_STANDALONE
#include "standalone_driver.h"
#endif
