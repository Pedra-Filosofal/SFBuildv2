/* Supplemental branch-coverage probes for early internal validation predicates.
   These call static declaration/distribution validators with deliberately
   failing inputs. They are white-box coverage tests, not public API contracts. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool try_declare(SF_Profile *p, bool commands) {
    sfz_Build b = {0}; b.p = p;
    bool ok = sfz_declare(&b, commands);
    if (b.tasks) sfz_free(&b);
    return ok;
}
static bool try_dist(sfz_Build *b, SF_Distributed *d) {
    b->o.distributed = d;
    return sfz_distribute_init(b);
}
int main(void) {
    sf_set_log(SF_LOG_QUIET);
    assert(sf_mkdirs("i_src")); assert(sf_mkdirs("i_out"));
    { FILE *f=fopen("i_src/in","wb"); assert(f && fputs("I",f)>=0 && !fclose(f)); }
    char *cmd[] = {"definitely-missing-internal-tool", NULL};
    const char *in[] = {"i_src/in"}, *out[] = {"i_out/p"};
    SF_Step good = {cmd,in,1,out,1,NULL};
    SF_Profile p = {0};
    assert(!try_declare(NULL, true));
    p = (SF_Profile){.root="i_src",.state="i_state",.steps=&good,.n=1,.workers=0};
    assert(!try_declare(&p, true));
    p.workers=1; p.steps=NULL; assert(!try_declare(&p,true));
    p.steps=&good; p.n=1000001u; assert(!try_declare(&p,true));
    p.n=0; p.steps=NULL; assert(!try_declare(&p,true));
    /* root/state lexical/containment guards (n=0, commands=false reaches them). */
    p = (SF_Profile){.root="/abs",.state="i_state",.workers=1};
    assert(!try_declare(&p,false));
    p.root="i_src"; p.state="../escape"; assert(!try_declare(&p,false));
    p.state="i_src/state"; assert(!try_declare(&p,false));
    p.state=""; assert(!try_declare(&p,false));
    p = (SF_Profile){.root=NULL,.state="i_state",.workers=1};
    assert(!try_declare(&p,false));
    p.root="i_src"; p.state=NULL; assert(!try_declare(&p,false));
    /* Step field validation after root/state are valid. */
    SF_Step s;
    p=(SF_Profile){.root="i_src",.state="i_state_x",.steps=&s,.n=1,.workers=1};
    s=(SF_Step){.argv=NULL,.in=in,.out=out}; s.no=1; assert(!try_declare(&p,true));
    char *no0[] = {NULL};
    s=(SF_Step){.argv=no0,.in=in,.out=out}; s.no=1; assert(!try_declare(&p,true));
    s=good; s.out=NULL; assert(!try_declare(&p,true));
    s=good; s.no=0; assert(!try_declare(&p,true));
    s=good; s.in=NULL; assert(!try_declare(&p,true));
    s=good; s.depfile="deps.d"; { sfz_Build bt={.p=&p,.temporal=true}; bt.p=&p; bool ok=sfz_declare(&bt,true); sfz_free(&bt); assert(!ok); }
    /* Distributed descriptor validation. */
    sfz_Build b={0}; sfz_Build nb={0}; b.guard="i_guard"; nb.guard=NULL;
    SF_Worker w={"host",1}; SF_Distributed d={.workers=&w,.n=1,.identity="id"};
    SF_Distributed bad=d; bad.identity=NULL; assert(!try_dist(&b,&bad));
    bad=d; bad.identity=""; assert(!try_dist(&b,&bad));
    bad=d; bad.workers=NULL; assert(!try_dist(&b,&bad));
    bad=d; bad.n=0; assert(!try_dist(&b,&bad));
    bad=d; bad.n=1025; assert(!try_dist(&b,&bad));
    assert(!try_dist(&nb,&d));
    SF_Distributed empty={0}; assert(!try_dist(&b,&empty));
    SF_Distributed one=d; SF_Worker bw={"host",0}; one.workers=&bw; assert(!try_dist(&b,&one));
    SF_Distributed dup=d; SF_Worker dw[2]={{"host",1},{"host",1}}; dup.workers=dw; dup.n=2; assert(!try_dist(&b,&dup));
    SF_Worker badhost={"bad host",1}; SF_Distributed bh=d; bh.workers=&badhost; assert(!try_dist(&b,&bh));
    SF_Worker dashhost={"-bad",1}; bh.workers=&dashhost; assert(!try_dist(&b,&bh));
    (void)nb; (void)try_dist;

    /* Stage path validation: invalid profile/step fields and ownership overlap. */
    SF_Paths roots = {0};
    #define TRY_STAGE(profile) do { sfz_Store sp = {0}; \
        assert(!sfz_stage_paths(&sp, &roots, &(profile))); sfz_store_free(&sp); } while (0)
    { SF_Profile q = (SF_Profile){.root="/abs",.state="s",.steps=&good,.n=1,.workers=1}; TRY_STAGE(q); }
    { SF_Profile q = (SF_Profile){.root="i_src",.state=NULL,.steps=&good,.n=1,.workers=1}; TRY_STAGE(q); }
    { SF_Profile q = (SF_Profile){.root="i_src",.state="s",.steps=NULL,.n=1,.workers=1}; TRY_STAGE(q); }
    { SF_Profile q = (SF_Profile){.root="i_src",.state="s",.steps=&good,.n=0,.workers=1}; TRY_STAGE(q); }
    { SF_Profile q = (SF_Profile){.root="i_src",.state="s",.steps=&good,.n=1000001u,.workers=1}; TRY_STAGE(q); }
    { SF_Step t=good; t.out=NULL; SF_Profile q=(SF_Profile){.root="i_src",.state="s",.steps=&t,.n=1,.workers=1}; TRY_STAGE(q); }
    { SF_Step t=good; t.no=0; SF_Profile q=(SF_Profile){.root="i_src",.state="s",.steps=&t,.n=1,.workers=1}; TRY_STAGE(q); }
    { SF_Step t=good; t.no=SIZE_MAX; SF_Profile q=(SF_Profile){.root="i_src",.state="s",.steps=&t,.n=1,.workers=1}; TRY_STAGE(q); }
    { SF_Step t=good; t.in=NULL; SF_Profile q=(SF_Profile){.root="i_src",.state="s",.steps=&t,.n=1,.workers=1}; TRY_STAGE(q); }
    roots.v = malloc(sizeof *roots.v); roots.v[0] = sfz_dup("i_src"); roots.n = 1;
    { SF_Step t=good; t.depfile=NULL; const char *outs[] = {"i_src/x"}; t.out=outs; t.no=1;
      SF_Profile q=(SF_Profile){.root="i_src",.state="i_state",.steps=&t,.n=1,.workers=1}; TRY_STAGE(q); }
    #undef TRY_STAGE
    sf_paths_free(&roots);

    /* Native C-object policy option-dependent early returns. */
    SF_Profile cp = {0}; SF_Options co;
    const char *byte_list[] = {"x"};
    const unsigned char *const local_list[] = {NULL};
    co = (SF_Options){.bytes=byte_list,.nbytes=1}; assert(sfz_c_object_policy(&cp,&co,false)==NULL);
    co = (SF_Options){.local=local_list}; assert(sfz_c_object_policy(&cp,&co,false)==NULL);
    co = (SF_Options){.temporal={.assumptions=SF_TRUSTED_TIME}}; assert(sfz_c_object_policy(&cp,&co,false)==NULL);
    co = (SF_Options){.cache=true}; assert(sfz_c_object_policy(&cp,&co,false)==NULL);
    co = (SF_Options){0}; free((void *)sfz_c_object_policy(&cp,&co,false));
    co = (SF_Options){0}; free((void *)sfz_c_object_policy(&cp,&co,true));
    puts("INTERNAL GUARDS OK");
    return 0;
}
