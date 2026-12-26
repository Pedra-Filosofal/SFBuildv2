/* Deterministic persistence fault-injection matrix. Compile with
   -DSF_BUILD_TEST_FAULTS; hook only exists in that build. Run from an empty
   working directory. Each scenario starts from a fresh isolated project. */
#define SF_BUILD_TEST_FAULTS
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *g_exe;
static int f_point, f_skip; static const char *f_needle; static bool f_once, f_fired, f_crash;
static bool fault_hook(int point, const char *path) {
    if (!f_point || point != f_point || !strstr(path, f_needle)) return false;
    if (f_skip > 0) { f_skip--; return false; }
    f_fired = true;
    if (f_crash) _Exit(86);
    if (f_once) f_point = 0;
    return true;
}
static void arm(int point, const char *needle, int skip, bool once) {
    f_point = point; f_needle = needle; f_skip = skip; f_once = once; f_fired = false;
    sf_test_fault_hook = fault_hook;
}
static void disarm(void) { f_point = 0; sf_test_fault_hook = NULL; }
static void put(const char *p, char c) { FILE *f=fopen(p,"wb"); assert(f && fputc(c,f)!=EOF && !fclose(f)); }
static char getc_file(const char *p) { FILE *f=fopen(p,"rb"); assert(f); int c=fgetc(f); assert(!fclose(f)); return (char)c; }
static int helper(int argc, char **argv) {
    int base = !strcmp(argv[1], "__helper") ? 2 : 1;
    assert(!strcmp(argv[base], "copy"));
    const char *input = argv[base + 1];
    const char *output = (base == 1 && argc == 6 && !strcmp(argv[4], "-o")) ? argv[5] : argv[base + 2];
    FILE *in=fopen(input,"rb"); assert(in); FILE *out=fopen(output,"wb"); assert(out);
    int c; while ((c=fgetc(in)) != EOF) assert(fputc(c,out) != EOF);
    assert(!fclose(in) && !fclose(out));
#ifndef _WIN32
    if (base == 1) assert(!chmod(output, 0700));
#endif
    return 0;
}
typedef struct {
    char *argv[6]; const char *in[1], *out[1]; SF_Step step; SF_Profile p;
} One;
static void one_init(One *f, const char *dir, const char *state) {
    assert(sf_mkdirs(dir)); assert(sf_chdir(dir)); assert(sf_mkdirs("src")); put("src/in", 'A');
    f->argv[0]=g_exe; f->argv[1]="__helper"; f->argv[2]="copy"; f->argv[3]="src/in"; f->argv[4]="out/p"; f->argv[5]=NULL;
    f->in[0]="src/in"; f->out[0]="out/p";
    f->step=(SF_Step){f->argv,f->in,1,f->out,1,NULL};
    f->p=(SF_Profile){"src",state,&f->step,1,1};
}
static void one_attach(One *f, const char *state) {
    f->argv[0]=g_exe; f->argv[1]="__helper"; f->argv[2]="copy"; f->argv[3]="src/in"; f->argv[4]="out/p"; f->argv[5]=NULL;
    f->in[0]="src/in"; f->out[0]="out/p";
    f->step=(SF_Step){f->argv,f->in,1,f->out,1,NULL};
    f->p=(SF_Profile){"src",state,&f->step,1,1};
}
static void one_done(void) { assert(sf_chdir("..")); }
static void note(const char *name) { printf("FAULT_CASE %-30s fired=%d\n", name, f_fired ? 1 : 0); }
#define EXPECT(expr, val) do { SF_Result got_=(expr); if(got_!=(val)){fprintf(stderr,"FAIL %s:%d expected %d got %d\n",__FILE__,__LINE__,(int)(val),(int)got_); abort();} } while(0)

typedef struct {
    char *argv[8]; const char *in[3], *out[1]; SF_Step step; SF_Profile p;
} Staged;
static void staged_init(Staged *f, const char *dir) {
    assert(sf_mkdirs(dir)); assert(sf_chdir(dir)); assert(sf_mkdirs("src"));
    put("src/in0", 'A'); put("src/in1", 'A'); put("src/in2", 'A');
    assert(sf_copy_file(g_exe, "gcc.exe") == SF_EXECUTED);
    f->argv[0]="./gcc.exe"; f->argv[1]="copy"; f->argv[2]="src/in0"; f->argv[3]="src/in1";
    f->argv[4]="-o"; f->argv[5]="out/p"; f->argv[6]=NULL;
    f->in[0]="src/in0"; f->in[1]="src/in1"; f->in[2]="src/in2"; f->out[0]="out/p";
    f->step=(SF_Step){f->argv,f->in,3,f->out,1,NULL};
    f->p=(SF_Profile){"src","state",&f->step,1,1};
}
static void staged_change(char c) { put("src/in0",c); put("src/in1",c); put("src/in2",c); }

static void product_before(void) {
    Staged f; staged_init(&f,"fault_prod_before"); SF_Options o={.stage_program_link=true};
    EXPECT(sf_build(&f.p,o), SF_EXECUTED); staged_change('B');
    arm(SF_FAULT_PRODUCT_BEFORE,"out/p",0,false); EXPECT(sf_build(&f.p,o), SF_ERROR); disarm();
    assert(getc_file("out/p")=='A');
    EXPECT(sf_build(&f.p,o), SF_EXECUTED); assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&f.p,o), SF_REUSED); note("product publish before rename"); one_done();
}
static void product_after(void) {
    Staged f; staged_init(&f,"fault_prod_after"); SF_Options o={.stage_program_link=true};
    EXPECT(sf_build(&f.p,o), SF_EXECUTED); staged_change('B');
    arm(SF_FAULT_PRODUCT_AFTER,"out/p",0,false); EXPECT(sf_build(&f.p,o), SF_ERROR); disarm();
    assert(getc_file("out/p")=='B'); /* rename happened; acknowledgement was lost */
    EXPECT(sf_build(&f.p,o), SF_EXECUTED); assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&f.p,o), SF_REUSED); note("product publish after rename"); one_done();
}
static void checkpoint_before(void) {
    One f; one_init(&f,"fault_ckpt_before","state");
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); put("src/in",'B');
    arm(SF_FAULT_PUBLISH_BEFORE,"state",0,false); EXPECT(sf_build(&f.p,(SF_Options){0}), SF_ERROR); disarm();
    assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_REUSED); note("checkpoint publish before rename"); one_done();
}
static void checkpoint_after(void) {
    One f; one_init(&f,"fault_ckpt_after","state");
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); put("src/in",'B');
    arm(SF_FAULT_PUBLISH_AFTER,"state",0,false); EXPECT(sf_build(&f.p,(SF_Options){0}), SF_ERROR); disarm();
    assert(getc_file("out/p")=='B');
    SF_Result r = sf_build(&f.p,(SF_Options){0}); assert(r != SF_ERROR); assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_REUSED); note("checkpoint publish after rename"); one_done();
}
static void checkpoint_sync(void) {
    One f; one_init(&f,"fault_sync","state"); SF_Options o={.sync_checkpoint=true};
    EXPECT(sf_build(&f.p,o), SF_EXECUTED); put("src/in",'B');
    arm(SF_FAULT_CHECKPOINT_SYNC,"state",0,false); EXPECT(sf_build(&f.p,o), SF_ERROR); disarm();
    assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&f.p,o), SF_EXECUTED); assert(getc_file("out/p")=='B'); EXPECT(sf_build(&f.p,o), SF_REUSED);
    note("checkpoint fsync/commit failure"); one_done();
}
static void stage_failures(void) {
    One f; one_init(&f,"fault_stage","state");
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); put("src/in",'B');
    arm(SF_FAULT_STAGE,"state.sf-tmp",0,false); EXPECT(sf_build(&f.p,(SF_Options){0}), SF_ERROR); disarm();
    assert(getc_file("out/p")=='B'); /* product written, old checkpoint retained */
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_REUSED); note("checkpoint temp creation failure"); one_done();
    Staged s; staged_init(&s,"fault_stage_product"); SF_Options o={.stage_program_link=true};
    EXPECT(sf_build(&s.p,o), SF_EXECUTED); staged_change('B');
    arm(SF_FAULT_STAGE,"out/p.sf-tmp",0,false); EXPECT(sf_build(&s.p,o), SF_ERROR); disarm();
    assert(getc_file("out/p")=='A');
    EXPECT(sf_build(&s.p,o), SF_EXECUTED); assert(getc_file("out/p")=='B');
    EXPECT(sf_build(&s.p,o), SF_REUSED); note("staged product temp failure"); one_done();
}
static void lock_failure(void) {
    One f; one_init(&f,"fault_lock","state");
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); put("src/in",'B');
    arm(SF_FAULT_LOCK,".lock",0,false); EXPECT(sf_build(&f.p,(SF_Options){0}), SF_ERROR); disarm();
    assert(getc_file("out/p")=='A');
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); assert(getc_file("out/p")=='B'); note("lock acquisition failure"); one_done();
}
static void cache_failures(void) {
    One f; one_init(&f,"fault_cache","state");
    SF_Options o={.cache=true,.cache_dir="cache",.bytes=f.out,.nbytes=1};
    EXPECT(sf_build(&f.p,o), SF_EXECUTED); put("src/in",'B');
    arm(SF_FAULT_PUBLISH_BEFORE,".blob",0,false); SF_Result r=sf_build(&f.p,o);
    assert(r==SF_EXECUTED && f_fired); disarm(); /* cache store is best-effort */
    assert(getc_file("out/p")=='B'); EXPECT(sf_build(&f.p,o), SF_REUSED);
    put("src/in",'C'); arm(SF_FAULT_PUBLISH_BEFORE,".entry",0,false); r=sf_build(&f.p,o);
    assert(r==SF_EXECUTED && f_fired); disarm();
    assert(getc_file("out/p")=='C'); EXPECT(sf_build(&f.p,o), SF_REUSED);
    /* Corrupted restore: remove accepted workspace state/product, fault the
       first product publish (restore path). The fallback execution's publish
       is the second occurrence and must produce correct bytes. */
    assert(sf_clean(&f.p)); r=sf_build(&f.p,o); assert(r==SF_EXECUTED && getc_file("out/p")=='C');
    assert(sf_clean(&f.p)); f.p.state="state2";
    arm(SF_FAULT_PUBLISH_BEFORE,"out/p",0,true); r=sf_build(&f.p,o); disarm();
    assert(r!=SF_ERROR && getc_file("out/p")=='C'); EXPECT(sf_build(&f.p,o), SF_REUSED);
    note("cache blob/entry/restore failures"); one_done();
}
static unsigned starts;
static void obs(void *u, const SF_Event *e) { (void)u; if (e->kind == SF_EVENT_START) starts++; }
typedef struct { char *argv[2][6]; const char *in[2][1],*out[2][1]; SF_Step step[2]; SF_Profile p; } Two;
static void two_init(Two *f) {
    assert(sf_mkdirs("fault_cancel")); assert(sf_chdir("fault_cancel")); assert(sf_mkdirs("src"));
    put("src/s0",'A'); put("src/s1",'A');
    for(int i=0;i<2;i++){
        char *a0=g_exe,*a1="__helper",*a2="copy"; (void)a0;
        f->argv[i][0]=g_exe; f->argv[i][1]=a1; f->argv[i][2]=a2;
        f->argv[i][3]=i?"src/s1":"src/s0"; f->argv[i][4]=i?"out/p1":"out/p0"; f->argv[i][5]=NULL;
        f->in[i][0]=i?"src/s1":"src/s0"; f->out[i][0]=i?"out/p1":"out/p0";
        f->step[i]=(SF_Step){f->argv[i],f->in[i],1,f->out[i],1,NULL};
    }
    f->p=(SF_Profile){"src","state",f->step,2,1};
}
static int cancel_calls;
static bool cancel_second(void *u) { (void)u; cancel_calls++; return cancel_calls >= 2; }
static void cancel_and_mutate(void) {
    Two f; two_init(&f);
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED);
    put("src/s0",'B'); put("src/s1",'B'); starts=0; cancel_calls=0; sf_set_observer((SF_Observer){.event=obs});
    SF_Options o={.keep_going=true,.cancelled=cancel_second};
    SF_Result r=sf_build(&f.p,o); sf_set_observer((SF_Observer){0});
    if(r!=SF_ERROR || starts!=1) fprintf(stderr,"cancel r=%d starts=%u calls=%d\n",(int)r,starts,cancel_calls);
    assert(r==SF_ERROR && starts==1);
    char v0=getc_file("out/p0"),v1=getc_file("out/p1"); assert((v0=='B' && v1=='A') || (v0=='A' && v1=='B'));
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED);
    assert(getc_file("out/p0")=='B' && getc_file("out/p1")=='B');
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_REUSED); note("cancel with keep-going"); one_done();
}
/* Mutate a source in the scheduler callback after initial observation; the
   post-execution reobservation must reject acceptance (no torn checkpoint). */
static bool mutate_on_next(void *u) {
    (void)u; static bool done;
    if(!done){
        done=true;
        /* Different size guarantees an observable stamp on coarse filesystems. */
        FILE *f=fopen("src/in","wb"); assert(f && fputs("CX",f)>=0 && !fclose(f));
    }
    return false;
}
static void mutation_during_build(void) {
    One f; one_init(&f,"fault_mutation","state");
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); put("src/in",'B');
    SF_Result r=sf_build(&f.p,(SF_Options){.cancelled=mutate_on_next}); assert(r==SF_ERROR);
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); assert(getc_file("out/p")=='C');
    EXPECT(sf_build(&f.p,(SF_Options){0}), SF_REUSED); note("source mutation during build"); one_done();
}
static void crash_checkpoint_rename(void) {
    for (int after=0; after<=1; after++) {
        One f; one_init(&f, after?"fault_crash_after":"fault_crash_before", "state");
        EXPECT(sf_build(&f.p,(SF_Options){0}), SF_EXECUTED); put("src/in",'B');
        char *args[]={g_exe,"__crash",after?"after":"before",NULL};
        SF_Process child={0}; int code=-1;
        assert(sf_process_start(&(SF_Command){.argv=args}, &child));
        assert(sf_process_wait(&child,&code) && code==86);
        assert(getc_file("out/p")=='B');
        SF_Result r=sf_build(&f.p,(SF_Options){0});
        if (after) assert(r!=SF_ERROR); else assert(r==SF_EXECUTED);
        assert(getc_file("out/p")=='B');
        EXPECT(sf_build(&f.p,(SF_Options){0}), SF_REUSED);
        note(after?"crash after checkpoint rename":"crash before checkpoint rename"); one_done();
    }
}
int main(int argc, char **argv) {
    setvbuf(stdout,NULL,_IONBF,0);
    if (argc>=2 && (!strcmp(argv[1], "__helper") || !strcmp(argv[1], "copy"))) return helper(argc,argv);
    g_exe=argv[0]; sf_set_log(SF_LOG_QUIET); sf_test_fault_hook=NULL;
    if (argc>=3 && !strcmp(argv[1],"__crash")) {
        One f; one_attach(&f,"state");
        f_crash=true;
        arm(!strcmp(argv[2],"after") ? SF_FAULT_PUBLISH_AFTER : SF_FAULT_PUBLISH_BEFORE, "state", 0, false);
        (void)sf_build(&f.p,(SF_Options){0});
        return 3; /* hook must have exited with 86 */
    }
    product_before(); product_after(); checkpoint_before(); checkpoint_after(); checkpoint_sync();
    stage_failures(); lock_failure(); cache_failures(); cancel_and_mutate(); mutation_during_build();
    crash_checkpoint_rename();
    puts("FAULT MATRIX OK"); return 0;
}
