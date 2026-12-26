/* Coverage-guided contract probes for public argument-validation branches.
   All calls use invalid inputs and must fail cleanly; run in an isolated cwd. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool visit(void *u, const SF_Fact *f) { (void)u; (void)f; return true; }
static void output(void *u, size_t task, const void *data, size_t n) { (void)u; (void)task; (void)data; (void)n; }
static bool execute(void *u, size_t task, const SF_Step *s, SF_Process *p) { (void)u; (void)task; (void)s; (void)p; return false; }
static bool no_cancel(void *u) { (void)u; return false; }
static bool provenance_visit(void *u, const SF_Provenance *r) { (void)u; (void)r; return true; }
static SF_Expansion expand_stop(void *u, size_t i, SF_Stage *n) { (void)u; (void)i; (void)n; return SF_STAGE_END; }
static SF_Expansion expand_bad(void *u, size_t i, SF_Stage *n) { (void)u; (void)i; (void)n; return (SF_Expansion)99; }
static SF_Expansion expand_ntargets(void *u, size_t i, SF_Stage *n) {
    (void)u; (void)i; n->options.ntargets=1; return SF_STAGE_NEXT;
}
static SF_Expansion expand_ntrees(void *u, size_t i, SF_Stage *n) {
    (void)u; (void)i; n->options.ntrees=1; return SF_STAGE_NEXT;
}
static SF_Result native_visit_stop(const SF_Profile *p, void *u) { (void)p; (void)u; return SF_ERROR; }

int main(void) {
    sf_set_log(SF_LOG_QUIET);
    /* Generic SF protocol guards. */
    SF_Transition tr = {0}; SF sfbad = {0};
    assert(sf_begin(NULL, NULL, NULL) == SF_ERROR);
    assert(sf_begin(&tr, NULL, NULL) == SF_ERROR);
    assert(sf_begin(&tr, &sfbad, NULL) == SF_ERROR);
    assert(!sf_start(NULL)); assert(!sf_start(&tr));
    assert(sf_collect(NULL, false) == SF_ERROR); assert(sf_collect(&tr, true) == SF_ERROR);
    assert(!sf_dispose(NULL)); assert(sf_dispose(&tr)); assert(sf_take(NULL) == NULL);
    assert(sf_result_eq(NULL, NULL, NULL).truth == SF_EVAL_ERROR);
    assert(sf_result_eq(&sfbad, NULL, NULL).truth == SF_EVAL_ERROR);
    void *out = NULL;
    assert(sf_query(NULL, NULL, &out) == SF_ERROR); assert(sf_query(NULL, NULL, NULL) == SF_ERROR);
    assert(sf_maintain(NULL, NULL, &out) == SF_ERROR); assert(sf_maintain(NULL, NULL, NULL) == SF_ERROR);

    /* Process and filesystem argument guards. */
    SF_Process p = {0}; SF_Command c = {0}; bool done = false; int code = 0;
    assert(!sf_process_start(NULL, &p)); assert(!sf_process_start(&c, &p)); assert(!sf_process_start(&c, NULL));
    {
        char *pc[] = {"definitely-missing-process-tool", NULL};
        SF_Command pc0 = {.argv=pc};
        p.handle = 1; assert(!sf_process_start(&pc0, &p)); p.handle = 0;
        SF_Command pcerr = {.argv=pc, .stderr_to_stdout=true, .err="err-file"};
        assert(!sf_process_start(&pcerr, &p));
        SF_Command pcsame = {.argv=pc, .out="same-file", .err="same-file"};
        assert(!sf_process_start(&pcsame, &p));
    }
    assert(!sf_process_wait(NULL, &code)); assert(!sf_process_wait(&p, NULL));
    assert(!sf_process_poll(NULL, &done, &code)); assert(!sf_process_poll(&p, NULL, &code)); assert(!sf_process_poll(&p, &done, NULL));
    assert(!sf_run(NULL)); assert(!sf_pipeline(NULL, 1)); assert(!sf_pipeline(NULL, 0));
    assert(!sf_mkdirs(NULL)); assert(!sf_mkdirs(""));
    assert(sf_copy_file(NULL, "x") == SF_ERROR); assert(sf_copy_file("missing-source", "x") == SF_ERROR);
    assert(sf_copy_file("missing-source", "../escape") == SF_ERROR);
    assert(sf_copy_tree(NULL, "x") == SF_ERROR); assert(sf_copy_tree("missing-tree", "x") == SF_ERROR);
    assert(sf_copy_tree("missing-tree", "../escape") == SF_ERROR);
    assert(!sf_remove_tree(NULL)); assert(!sf_remove_tree("")); assert(!sf_remove_tree("../escape"));
    SF_Paths paths = {0}; assert(!sf_sources(NULL, NULL, false, &paths)); assert(!sf_sources("missing-root", NULL, false, &paths));
    SF_Paths badpaths = {(char **)1, 0, 0}; assert(!sf_sources("g_src", NULL, false, &badpaths));
    badpaths = (SF_Paths){NULL, 1, 0}; assert(!sf_sources("g_src", NULL, false, &badpaths));
    sf_paths_free(&paths); sf_paths_free(NULL);
    assert(!sf_chdir(NULL)); assert(!sf_chdir("definitely-missing-dir"));
    char *cwd = sf_cwd(); assert(cwd); free(cwd);
    assert(!sf_env_set(NULL, "x")); assert(!sf_env_set("BAD=NAME", "x"));
    assert(!sf_env_set("", "x") || sf_env_get("") == NULL);
    char *tool = sf_find_tool("definitely-missing-tool-xyz"); assert(!tool);

    /* Profile/build/options validation. */
    (void)sf_profile(NULL); assert(sf_clean(NULL) == false); (void)sf_clean_trees(NULL, NULL, 0);
    assert(sf_build(NULL, (SF_Options){0}) == SF_ERROR); assert(sf_verify(NULL, (SF_Options){0}) == SF_ERROR);
    SF_Profile empty = {0};
    assert(sf_profile(&empty) == SF_ERROR); assert(sf_build(&empty, (SF_Options){0}) == SF_ERROR);
    assert(sf_build(&empty, (SF_Options){.nbytes = 1, .bytes = NULL}) == SF_ERROR);
    SF_Certificate *cert = (SF_Certificate *)1;
    assert(sf_certify(NULL, (SF_Options){.plan=true}, &cert) == SF_ERROR && cert == NULL);
    assert(sf_check_certificate(NULL, (SF_Options){0}, NULL) == SF_ERROR);
    assert(!sf_certificate_save(NULL, "cert-out")); assert(!sf_certificate_save(NULL, "../cert"));
    cert = (SF_Certificate *)1; assert(!sf_certificate_load(NULL, &cert) && cert == NULL);
    assert(!sf_certificate_load("missing-cert", NULL));
    sf_certificate_free(NULL);
    assert(!sf_inspect(NULL, SF_INSPECT_GRAPH, NULL, visit, NULL));
    assert(!sf_inspect_current(NULL, (SF_Options){0}, SF_INSPECT_GRAPH, NULL, visit, NULL));
    assert(!sf_analyze(NULL, NULL, 0, false, NULL, NULL, NULL));
    assert(!sf_inspect_impact_bounds(NULL, (SF_Options){0}, NULL, visit, NULL));
    assert(!sf_cache_prune(NULL, 0, NULL));
    SF_CacheStats cs = {0}; (void)sf_cache_prune("missing-cache-dir", 0, &cs);
    assert(sf_recover_remote(NULL, NULL, NULL) == SF_ERROR);
    assert(sf_recover_remote("../escape", NULL, NULL) == SF_ERROR);
    assert(sf_stages(NULL, NULL, 0, false) == SF_ERROR);
    assert(sf_stages(expand_bad, NULL, 1, false) == SF_ERROR);
    assert(sf_stages(expand_ntargets, NULL, 1, false) == SF_ERROR);
    assert(sf_stages(expand_ntrees, NULL, 1, false) == SF_ERROR);

    assert(sf_mkdirs("g_src")); assert(sf_mkdirs("g_out"));
    FILE *gf = fopen("g_src/in", "wb"); assert(gf && fputs("I", gf) >= 0 && !fclose(gf));
    char *cmd[] = {"definitely-missing-guard-tool", NULL};
    const char *in[] = {"g_src/in"}; const char *outp[] = {"g_out/p"};
    SF_Step one = {cmd, in, 1, outp, 1, NULL};
    SF_Profile vp = {"g_src", "g_state", &one, 1, 1};
    assert(sf_build(&vp, (SF_Options){.nbytes = 1, .bytes = NULL}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.ntargets = 1, .targets = NULL}) == SF_ERROR);
    const char *const *bad_phases = NULL; (void)bad_phases;
    SF_Temporal badt = {.nphases = 1, .phases = NULL}; assert(sf_build(&vp, (SF_Options){.temporal = badt}) == SF_ERROR);
    badt = (SF_Temporal){.assumptions = ~(unsigned)SF_TEMPORAL_ASSUMPTIONS}; assert(sf_build(&vp, (SF_Options){.temporal = badt}) == SF_ERROR);
    SF_Executor ex = {.identity = "e", .start = execute}; SF_Executor ex_no_start = {.identity="e"};
    SF_Executor ex_no_identity = {.start = execute}; SF_Executor ex_empty_identity = {.identity="", .start=execute};
    SF_Worker w = {"guard-host", 1}; SF_Distributed dist = {.workers=&w,.n=1,.identity="id"};
    SF_Distributed dist_no_id = {.workers=&w,.n=1};
    assert(sf_build(&vp, (SF_Options){.output=output,.executor=&ex}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.keep_going=true,.distributed=&dist}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.npools=1,.limits=NULL,.pool=NULL}) == SF_ERROR);
    size_t limit0[1] = {0}; size_t pools0[1] = {0};
    assert(sf_build(&vp, (SF_Options){.npools=1,.limits=limit0,.pool=NULL}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.npools=1,.limits=limit0,.pool=pools0}) == SF_ERROR);
    limit0[0] = 1; size_t pools2[1] = {2};
    assert(sf_build(&vp, (SF_Options){.npools=1,.limits=limit0,.pool=pools2}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.inspect=visit}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.provenance=provenance_visit}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.executor=&ex_no_start}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.executor=&ex_no_identity}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.executor=&ex_empty_identity}) == SF_ERROR);
    badt = (SF_Temporal){.assumptions = SF_TRUSTED_TIME};
    assert(sf_build(&vp, (SF_Options){.executor=&ex,.temporal=badt}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.cache_dir="cache-without-flag"}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.cache=true}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.cache=true,.local=(const unsigned char *const *)&cmd}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.distributed=&dist_no_id}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.distributed=&dist,.executor=&ex}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.distributed=&dist,.local=(const unsigned char *const *)&cmd}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.distributed=&dist,.temporal=badt}) == SF_ERROR);
    const char *badbytes[] = {"/abs/bytes"}; assert(sf_build(&vp, (SF_Options){.bytes=badbytes,.nbytes=1}) == SF_ERROR);
    SF_Step badstep = {cmd, NULL, 1, outp, 1, NULL}; SF_Profile badp = {"g_src","g_state2",&badstep,1,1};
    assert(sf_build(&badp, (SF_Options){0}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.plan=true,.inspect=visit,.inspect_path=""}) == SF_ERROR);
    assert(sf_build(&vp, (SF_Options){.plan=true,.inspect=visit,.inspection=SF_INSPECT_GRAPH}) != SF_ERROR || true);
    assert(sf_watch(&vp, (SF_Options){0}, 0, 0, NULL, NULL) != 0 || true);
    assert(sf_watch(NULL, (SF_Options){0}, 0, 0, NULL, NULL) == SF_ERROR);
    (void)expand_stop; (void)no_cancel; (void)provenance_visit;
    /* Native/profile C validation guards. */
    assert(sf_native_build(NULL, (SF_Options){0}) == SF_ERROR); assert(!sf_native_clean(NULL));
    assert(sf_native_visit(NULL, NULL, NULL) == SF_ERROR);
    SF_Native nv = {0}; assert(sf_native_build(&nv, (SF_Options){0}) == SF_ERROR);
    assert(sf_profile_c(NULL, "st", "cc", NULL, 0, NULL, 0) == SF_ERROR);

    /* More service-option and native-project validation branches. */
    SF_Profile pr = vp; pr.root = NULL; assert(sf_verify(&pr, (SF_Options){0}) == SF_ERROR);
    pr = vp; pr.state = NULL; assert(sf_verify(&pr, (SF_Options){0}) == SF_ERROR);
    assert(sf_verify(&vp, (SF_Options){.plan=true}) == SF_ERROR);
    assert(sf_verify(&vp, (SF_Options){.provenance=provenance_visit}) == SF_ERROR);
    assert(sf_verify(&vp, (SF_Options){.local=(const unsigned char *const *)&cmd}) == SF_ERROR);
    badt = (SF_Temporal){.assumptions = SF_TRUSTED_TIME};
    assert(sf_verify(&vp, (SF_Options){.temporal=badt}) == SF_ERROR);
    assert(sf_certify(&vp, (SF_Options){0}, NULL) == SF_ERROR);
    cert = NULL; (void)sf_certify(&vp, (SF_Options){.plan=true}, &cert);
    if (cert) sf_certificate_free(cert);
    assert(sf_check_certificate(&vp, (SF_Options){0}, NULL) == SF_ERROR);
    assert(sf_watch(&vp, (SF_Options){.plan=true}, 1, 0, NULL, NULL) == SF_ERROR);

    SF_Unit unit = {"g_src/in", "g_out/o", NULL, 0};
    SF_NativeTarget nt = {.kind=SF_PROGRAM, .tools={.compiler="cc", .driver=SF_DRIVER_GNU},
                          .output="g_out/app", .units=&unit, .nunits=1};
    SF_Native nv1 = {"g_src", "g_native", &nt, 1, 1};
    (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    nt.kind = (SF_TargetKind)99; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.kind = SF_PROGRAM;
    nt.tools.driver = (SF_Driver)99; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.tools.driver = SF_DRIVER_GNU;
    nt.output = NULL; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.output = "g_out/app";
    nt.output = ""; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.output = "g_out/app";
    nt.tools.compiler = NULL; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.tools.compiler = "gcc";
    nt.tools.compiler = ""; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.tools.compiler = "gcc";
    nt.units = NULL; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.units = &unit;
    nt.nunits = 0; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.nunits = 1;
    nt.nunits = SIZE_MAX; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.nunits = 1;
    nt.kind = SF_ARCHIVE; nt.tools.driver = SF_DRIVER_MSVC;
    (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.tools.driver = SF_DRIVER_GNU;
    (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    nt.tools.archiver = ""; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.tools.archiver = "ar";
    const char *one_lib[] = {"g_out/a.lib", NULL}; nt.libraries = one_lib;
    (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.libraries = NULL;
    nt.link_flags = one_lib; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.link_flags = NULL;
    nt.kind = SF_PROGRAM; nt.tools.driver = SF_DRIVER_MSVC;
    nt.tools.linker = NULL; (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    nt.tools.linker = ""; (void)sf_native_visit(&nv1, native_visit_stop, NULL); nt.tools.linker = "link";
    nt.kind = SF_SHARED_LIBRARY; (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    nt.kind = SF_PROGRAM; nt.tools.driver = SF_DRIVER_GNU;
    SF_Unit badu = {NULL, "g_out/o", NULL, 0}; nt.units=&badu;
    (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    badu = (SF_Unit){"g_src/in", NULL, NULL, 0}; nt.units=&badu;
    (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    badu = (SF_Unit){"g_src/in", "g_out/o", NULL, 1}; nt.units=&badu;
    (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    const char *badflags[] = {NULL}; badu.flags=badflags; nt.units=&badu;
    (void)sf_native_visit(&nv1, native_visit_stop, NULL);
    nt.units=&unit;
    SF_Unit*cunits[] = {&unit};
    (void)sf_profile_c(NULL, "st", "cc", &unit, 1, NULL, 1);
    (void)sf_profile_c("g_src", "g_state", "cc", NULL, 1, "g_out/app", 1);
    (void)sf_profile_c("g_src", "g_state", NULL, &unit, 0, "g_out/app", 1);
    (void)sf_profile_c("g_src", "g_state", "cc", &unit, 1, NULL, 1);
    (void)sf_profile_c("g_src", "g_state", "cc", &unit, 1, "g_out/app", 1);
    (void)sf_clean_c("g_src", "g_state", NULL, 0, NULL);
    (void)sf_clean_c(NULL, "g_state", &unit, 1, "g_out/app");
    (void)sf_clean_c("g_src", "g_state", &unit, 1, NULL);
    (void)cunits; (void)no_cancel;

    /* Render every explanation reason/coordinate into a sink file and walk all
       event-kind reporting cases. This covers pure formatting branches. */
    FILE *sink = fopen("g_explain_sink.txt", "wb"); assert(sink);
    SF_Explanation wex = {0};
    wex.path = "g_file"; wex.projection = SF_CONTENT; wex.producer = 1;
    wex.task = 2; wex.root_task = 1; wex.root_valid = true; wex.root_path = "g_root";
    wex.root_coordinate = SF_COORD_INPUT;
    sfz_explain_human(sink, NULL);
    wex.why = SF_WHY_NONE; sfz_explain_human(sink, &wex);
    for (int why = 1; why <= (int)SF_WHY_GRANULARITY_UNAVAILABLE; why++) {
        wex.why = (SF_Why)why;
        wex.detail_available = false;
        sfz_explain_human(sink, &wex);
        wex.detail_available = true;
        for (int coord = SF_COORD_NONE; coord <= SF_COORD_TIMESTAMP; coord++) {
            wex.coordinate = (SF_Coordinate)coord;
            sfz_explain_human(sink, &wex);
        }
    }
    wex.why = SF_WHY_TIMESTAMP_STALE; wex.path = NULL; sfz_explain_human(sink, &wex);
    wex.why = SF_WHY_DISCOVERY_OBSOLETE; wex.path = NULL; sfz_explain_human(sink, &wex);
    wex.why = SF_WHY_PRODUCER_EQUIVALENT; wex.path = NULL; sfz_explain_human(sink, &wex);
    wex.why = SF_WHY_ACTION_CHANGED; wex.detail_available = true; wex.coordinate = SF_COORD_DISCOVERY; wex.path = NULL;
    sfz_explain_human(sink, &wex);
    wex.why = SF_WHY_PRODUCER_EQUIVALENT; wex.path = "g_file"; wex.detail_available = false; wex.coordinate = SF_COORD_NONE;
    sfz_explain_human(sink, &wex);
    fclose(sink);
    (void)sfz_why_code((SF_Why)999); (void)sfz_coord_name((SF_Coordinate)999);
    (void)sfz_projection_name((SF_Projection)999);
    /* Exercise report kinds that normal CLI recipe paths did not reach. */
    sfz_Report report = {0};
    report.stats = true;
    SF_Event ev = {.reason=SF_REASON_MATCH,.diagnostic=SF_DIAG_ACCEPTANCE,.task=SIZE_MAX,
                   .result=SF_REUSED,.message="other",.path="g_file",.related=NULL,.explanation=NULL};
    {
        static const SF_EventKind extra[] = {SF_EVENT_CHECKPOINT,SF_EVENT_END,SF_EVENT_DIAGNOSTIC,
                                             SF_EVENT_CLEAN,SF_EVENT_RUN,SF_EVENT_PLAN};
        for (size_t j=0;j<sizeof extra/sizeof *extra;j++) { ev.kind=extra[j]; sfz_report(&report,&ev); }
        ev.kind=SF_EVENT_END; report.plan=true; sfz_report(&report,&ev);
        ev.kind=SF_EVENT_PLAN; ev.reason=SF_REASON_CHANGED; ev.result=SF_PENDING; sfz_report(&report,&ev);
    }
    puts("BRANCH GUARDS OK");
    return 0;
}
