/* Regressions for the eight reported field findings:
   compact shared discovery diagnostics, namespace stability, null-profile
   cleanup, staged linker preservation with flags, component insertion,
   EXPLAIN result order, per-task environment attribution, and (on POSIX)
   kernel wait support. The POSIX wait strategy is exercised by the full
   suite; this program checks the visible contracts on every platform. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fputs(text, f) >= 0); assert(!fclose(f));
}
static void copy_file(const char *src, const char *dst) {
    FILE *a=fopen(src,"rb"); assert(a); FILE *b=fopen(dst,"wb"); assert(b);
    char buf[4096]; size_t n;
    while ((n=fread(buf,1,sizeof buf,a))) assert(fwrite(buf,1,n,b)==n);
    assert(!ferror(a)); assert(!fclose(a)); assert(!fclose(b));
}
static long file_size(const char *path) {
    FILE *f=fopen(path,"rb"); assert(f);
    assert(!fseek(f,0,SEEK_END)); long n=ftell(f); assert(!fclose(f)); return n;
}
typedef struct { size_t pending, reused, starts, reuses; unsigned coord; SF_Reason reason;
                 char path[160]; } Watch;
static void watch_event(void *u, const SF_Event *e) {
    Watch *w = u;
    if (e->kind == SF_EVENT_EXPLAIN) {
        if (e->result == SF_PENDING) w->pending++;
        if (e->result == SF_REUSED) w->reused++;
        w->coord = e->explanation ? (unsigned)e->explanation->coordinate : 0;
        w->reason = e->reason;
        w->path[0] = 0;
        if (e->explanation && e->explanation->path)
            snprintf(w->path, sizeof w->path, "%s", e->explanation->path);
    } else if (e->kind == SF_EVENT_START) w->starts++;
    else if (e->kind == SF_EVENT_REUSE) w->reuses++;
}
static void use_watch(Watch *w) {
    memset(w,0,sizeof *w); sf_set_observer((SF_Observer){.user=w,.event=watch_event});
}
static const char *executable_arg;
static void explain_order(void) {
    assert(sf_mkdirs("rs-src")); put("rs-src/in", "a");
    char *cmd[] = {(char *)executable_arg, "copy", "rs-src/in", "rs-out", NULL};
    const char *in[] = {"rs-src/in"}, *out[] = {"rs-out"};
    SF_Step step = {cmd, in, 1, out, 1, NULL};
    SF_Profile p = {"rs-src", "rs-explain.state", &step, 1, 1};
    Watch w; SF_Observer old = sf_set_observer((SF_Observer){.user=&w,.event=watch_event});
    memset(&w,0,sizeof w);
    assert(sf_build(&p, (SF_Options){.explain=true}) == SF_EXECUTED);
    assert(w.pending > 0 && w.reused == 0); /* EXPLAIN must say pending before START */
    sf_set_observer(old);
}
static void null_workers(void) {
    char *cmd[] = {(char *)executable_arg, "copy", "rs-src/in", "rs-bad-out", NULL};
    const char *in[] = {"rs-src/in"}, *out[] = {"rs-bad-out"};
    SF_Step step = {cmd, in, 1, out, 1, NULL};
    SF_Profile p = {"rs-src", "rs-bad.state", &step, 1, 0};
    assert(!sf_clean(&p));
    SF_Analysis analysis = {0};
    assert(!sf_analyze(&p, NULL, 0, false, &analysis, NULL, NULL));
    assert(!sf_inspect(&p, SF_INSPECT_TARGETS, NULL, NULL, NULL));
    assert(!sf_inspect_current(&p, (SF_Options){0}, SF_INSPECT_TARGETS, NULL, NULL, NULL));
}
static void staged_link_with_flags(void) {
    assert(sf_mkdirs("rs-link-src")); put("rs-link-src/main.c", "int main(void){return 0;}\n");
    char *cc = sf_find_cc(); assert(cc);
    SF_Project p = {.sources="rs-link-src", .output="rs-link-app.exe", .objects="rs-link-obj",
                    .state="rs-link.state", .cc=cc, .workers=2,
                    .flags=SF_ARGS("-O0"), .link_flags=SF_ARGS("-lm")};
    assert(sf_project_build(p, (SF_Options){0}) == SF_EXECUTED);
    long before = file_size(p.output);
    assert(before > 0);
    put("rs-link-src/main.c", "int missing_reported_symbol(void); int main(void){return missing_reported_symbol();}\n");
    assert(sf_project_build(p, (SF_Options){0}) == SF_ERROR);
    /* The old output must survive a linker failure even with extra link flags. */
    assert(file_size(p.output) == before);
    free(cc);
}
static void namespace_stability(void) {
    assert(sf_mkdirs("rs-ns-src"));
    put("rs-ns-src/a.c", "int a(void){return 1;}\n");
    put("rs-ns-src/b.c", "int a(void); int main(void){return a();}\n");
    char *cc = sf_find_cc(); assert(cc);
    SF_Project p = {.sources="rs-ns-src", .output="rs-ns-app.exe", .objects="rs-ns-obj",
                    .state="rs-ns.state", .cc=cc, .workers=2, .flags=SF_ARGS("-O0")};
    Watch w; SF_Observer old = sf_set_observer((SF_Observer){.user=&w,.event=watch_event}); memset(&w,0,sizeof w);
    assert(sf_project_build(p,(SF_Options){0}) == SF_EXECUTED);
    assert(w.starts >= 3);
    put("rs-ns-src/unrelated.txt", "not an include\n");
    use_watch(&w);
    assert(sf_project_build(p,(SF_Options){0}) == SF_REUSED);
    assert(w.starts == 0);
    /* Replace a source atomically with identical bytes. Directory metadata
       changes, but only that unit's own physical stamp may require execution. */
    copy_file("rs-ns-src/a.c", "rs-ns-src/a.c.tmp");
#ifdef _WIN32
    assert(MoveFileExA("rs-ns-src/a.c.tmp", "rs-ns-src/a.c", MOVEFILE_REPLACE_EXISTING));
#else
    assert(!rename("rs-ns-src/a.c.tmp", "rs-ns-src/a.c"));
#endif
    use_watch(&w);
    assert(sf_project_build(p,(SF_Options){0}) == SF_EXECUTED);
    assert(w.starts <= 1);
    /* A never-seen basename is unrelated until some task includes it. */
    put("rs-ns-src/new.h", "#define NEW_VALUE 1\n");
    use_watch(&w);
    assert(sf_project_build(p,(SF_Options){0}) == SF_REUSED);
    assert(w.starts == 0);
    sf_set_observer(old); free(cc);
}
static void environment_attribution(void) {
    assert(sf_mkdirs("rs-env-src")); put("rs-env-src/in", "e");
    char *cmd[] = {(char *)executable_arg, "copy", "rs-env-src/in", "rs-env-out", NULL};
    const char *in[] = {"rs-env-src/in"}, *out[] = {"rs-env-out"};
    SF_Step step = {cmd,in,1,out,1,NULL};
    SF_Profile p = {"rs-env-src", "rs-env.state", &step, 1, 1};
    assert(sf_env_set("RS_UNRELATED_ENV", NULL));
    assert(sf_build(&p,(SF_Options){0}) == SF_EXECUTED);
    assert(sf_env_set("RS_UNRELATED_ENV", "changed"));
    Watch w; SF_Observer old=sf_set_observer((SF_Observer){.user=&w,.event=watch_event}); memset(&w,0,sizeof w);
    assert(sf_build(&p,(SF_Options){.explain=true}) == SF_EXECUTED);
    assert(w.reason == SF_REASON_CHANGED && w.coord == SF_COORD_ENVIRONMENT);
    sf_set_observer(old); assert(sf_env_set("RS_UNRELATED_ENV", NULL));
}
static void compact_checkpoint(void) {
    assert(sf_mkdirs("rs-cp-src")); assert(sf_mkdirs("rs-cp-out"));
    put("rs-cp-src/in", "a");
    enum { ND = 1024, NT = 64 };
    char deps[ND][24], outs[NT][32], depfiles[NT][32];
    for (int i=0;i<ND;i++) {
        snprintf(deps[i],sizeof deps[i], "rs-cp-src/d%04d", i);
        put(deps[i], "d");
    }
    SF_Step *steps = sf_priv_zero(NT, sizeof *steps);
    char ***argvs = sf_priv_zero(NT, sizeof *argvs);
    const char *ins[] = {"rs-cp-src/in"};
    const char **outv = sf_priv_zero(NT, sizeof *outv);
    for (int i=0;i<NT;i++) {
        snprintf(outs[i],sizeof outs[i], "rs-cp-out/o%04d", i);
        snprintf(depfiles[i],sizeof depfiles[i], "rs-cp-out/o%04d.d", i);
        char **a = argvs[i] = sf_priv_zero(7 + ND, sizeof *a);
        a[0]=(char *)executable_arg; a[1]="depgen"; a[2]=outs[i]; a[3]=depfiles[i]; a[4]="rs-cp-src/in";
        for (int j=0;j<ND;j++) a[5+j]=deps[j];
        outv[i]=outs[i];
        steps[i]=(SF_Step){a,ins,1,&outv[i],1,depfiles[i]};
    }
    SF_Profile p={"rs-cp-src","rs-cp.state",steps,NT,8};
    assert(sf_build(&p,(SF_Options){0}) == SF_EXECUTED);
    long n = file_size(p.state);
    /* The old per-task layout was NT*ND*44 ≈ 2.9 MB before other fields. */
    assert(n > 0 && n < 600000);
    assert(sf_build(&p,(SF_Options){0}) == SF_REUSED);
    assert(sf_build(&p,(SF_Options){0}) == SF_REUSED);
    /* Shared group components remain usable for last-entry explanation. */
    put(deps[ND - 1], "changed");
    Watch cw; SF_Observer co=sf_set_observer((SF_Observer){.user=&cw,.event=watch_event}); memset(&cw,0,sizeof cw);
    assert(sf_build(&p,(SF_Options){.explain=true}) == SF_EXECUTED);
    assert(cw.coord == SF_COORD_DISCOVERY && strstr(cw.path, "d1023"));
    sf_set_observer(co);
    for (int i=0;i<NT;i++) free(argvs[i]);
    free(argvs); free(outv); free(steps);
}
int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "copy")) { copy_file(argv[2], argv[3]); return 0; }
    if (argc >= 5 && !strcmp(argv[1], "depgen")) {
        put(argv[2], "generated");
        FILE *f=fopen(argv[3],"wb"); assert(f);
        fprintf(f,"sf: %s",argv[4]);
        for (int i=5;i<argc;i++) fprintf(f," %s",argv[i]);
        assert(fputs("\n",f) >= 0); assert(!fclose(f)); return 0;
    }
    assert(argc >= 1 && argv[0] && argv[0][0]);
    executable_arg = argv[0];
    sf_set_log(SF_LOG_QUIET);
    explain_order();
    null_workers();
    staged_link_with_flags();
    namespace_stability();
    environment_attribution();
    compact_checkpoint();
    puts("REPORTED FIXES OK");
    return 0;
}
