/* Horizontal incremental differential oracle.
   A deterministic helper executable is driven by random DAGs (modes/keys/inputs).
   After every mutation: incremental build must succeed, immediate no-op must be
   SF_REUSED with zero task starts, and every demanded output must be byte-equal
   to a fresh clean build in an oracle directory. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TASKS 8
#define MAX_IN 4
#define NSRC 3
#define MAX_BYTES 96
typedef struct {
    int nin;
    int in[MAX_IN]; /* -(source+1) or task index < self */
    int key;
    char out[32];
    char *argv[16];
    char args[16][24];
} Task;
typedef struct { unsigned char b[MAX_BYTES]; size_t n; } Bytes;

static char *g_exe;
static volatile unsigned starts;
static void on_event(void *u, const SF_Event *e) { (void)u; if (e->kind == SF_EVENT_START) starts++; }
static Bytes read_file_bytes(const char *p) {
    Bytes b; b.n = 0; FILE *f = fopen(p, "rb"); assert(f);
    b.n = fread(b.b, 1, sizeof b.b, f); assert(!ferror(f)); fclose(f); return b;
}
static void write_file_bytes(const char *p, const Bytes *b) {
    FILE *f = fopen(p, "wb"); assert(f); assert(fwrite(b->b, 1, b->n, f) == b->n); assert(!fclose(f));
}
static int helper(int argc, char **argv) {
    /* self __helper map OUT KEY IN... */
    if (argc == 7 && !strcmp(argv[2], "split")) {
        /* self __helper split OUT1 OUT2 KEY IN */
        Bytes in = read_file_bytes(argv[6]); int key = atoi(argv[5]);
        Bytes a; a.n = in.n; Bytes b; b.n = in.n;
        for (size_t i = 0; i < in.n; i++) {
            a.b[i] = (unsigned char)(in.b[i] ^ (unsigned char)key);
            b.b[i] = (unsigned char)(in.b[i] ^ (unsigned char)(key + 0x5a) ^ (unsigned char)i);
        }
        write_file_bytes(argv[3], &a); write_file_bytes(argv[4], &b);
        return 0;
    }
    assert(argc >= 5 && !strcmp(argv[2], "map"));
    const char *out = argv[3]; int key = atoi(argv[4]);
    Bytes r; r.n = 0;
    if (argc == 5) { r.b[r.n++] = (unsigned char)key; }
    for (int a = 5; a < argc; a++) {
        Bytes in = read_file_bytes(argv[a]);
        for (size_t i = 0; i < in.n && r.n < MAX_BYTES; i++)
            r.b[r.n++] = (unsigned char)(in.b[i] ^ (unsigned char)(key + 31 * (a - 5)));
    }
    write_file_bytes(out, &r);
    return 0;
}
static void path_for_input(int id, char *buf, size_t cap) {
    if (id < 0) snprintf(buf, cap, "src/s%d", -id - 1);
    else snprintf(buf, cap, "out/t%d", id);
}
/* Stable path storage for declared inputs. */
static char g_inpaths[MAX_TASKS][MAX_IN][24];
static const char *g_inputs[MAX_TASKS][MAX_IN];
static const char *g_outs[MAX_TASKS];
static SF_Profile build_profile(Task *tasks, int n, SF_Step *steps) {
    for (int i = 0; i < n; i++) {
        Task *t = tasks + i;
        int k = 0; t->argv[k++] = g_exe; t->argv[k++] = "__helper"; t->argv[k++] = "map";
        t->argv[k++] = t->out; snprintf(t->args[0], sizeof t->args[0], "%d", t->key); t->argv[k++] = t->args[0];
        for (int j = 0; j < t->nin; j++) {
            path_for_input(t->in[j], g_inpaths[i][j], sizeof g_inpaths[i][j]);
            g_inputs[i][j] = g_inpaths[i][j];
            t->argv[k++] = g_inpaths[i][j];
        }
        t->argv[k] = NULL;
        g_outs[i] = t->out;
        steps[i] = (SF_Step){t->argv, g_inputs[i], (size_t)t->nin, &g_outs[i], 1, NULL};
    }
    return (SF_Profile){"src", "state", steps, (size_t)n, 2};
}
static unsigned rng_state = 0x9e3779b9u;
static unsigned rnd(void) { unsigned x = rng_state; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rng_state = x; }
static Bytes source_bytes[NSRC];
static void make_source(int s) {
    Bytes b; b.n = 4 + rnd() % (MAX_BYTES - 4);
    for (size_t i = 0; i < b.n; i++) b.b[i] = (unsigned char)((s * 53 + i * 17 + rnd()) & 255);
    source_bytes[s] = b;
}
static void copy_sources(const char *dstroot) {
    char p[128];
    for (int s = 0; s < NSRC; s++) { snprintf(p, sizeof p, "%s/src/s%d", dstroot, s); write_file_bytes(p, &source_bytes[s]); }
}
static int errors;
#define FAIL(...) do { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); errors++; } while (0)

static void deterministic_scenarios(void) {
    Task tasks[MAX_TASKS]; SF_Step steps[MAX_TASKS];
    memset(tasks, 0, sizeof tasks); memset(steps, 0, sizeof steps);
    int n = 2;
    tasks[0].nin = 1; tasks[0].in[0] = -1; tasks[0].key = 0; strcpy(tasks[0].out, "out/t0");
    tasks[1].nin = 1; tasks[1].in[0] = 0; tasks[1].key = 7; strcpy(tasks[1].out, "out/t1");
    sf_remove_tree("det"); assert(sf_mkdirs("det/src")); assert(sf_chdir("det"));
    char *base = sf_cwd(); assert(base);
    make_source(0); source_bytes[1] = source_bytes[2] = source_bytes[0]; copy_sources(".");
    SF_Profile p = build_profile(tasks, n, steps);
    for (int scenario = 0; scenario < 7; scenario++) {
        SF_Result r;
        switch (scenario) {
        case 0: break; /* initial */
        case 1: break; /* immediate noop baseline below */
        case 2: make_source(0); copy_sources("."); break; /* edit source */
        case 3: { Bytes b = source_bytes[0]; write_file_bytes("src/s0", &b); break; } /* touch same bytes */
        case 4: { FILE *f = fopen("out/t1", "wb"); fputc('!', f); fclose(f); break; } /* corrupt product */
        case 5: assert(!remove("out/t0")); break; /* delete producer */
        case 6: tasks[1].key += 13; break; /* change action */
        }
        p = build_profile(tasks, n, steps);
        if (scenario == 1) {
            starts = 0; sf_set_observer((SF_Observer){.event = on_event});
            r = sf_build(&p, (SF_Options){0}); starts = starts; sf_set_observer((SF_Observer){0});
            if (r != SF_REUSED || starts != 0) FAIL("det noop result=%d starts=%u", (int)r, starts);
            continue;
        }
        (void)r;
        starts = 0; sf_set_observer((SF_Observer){.event = on_event});
        r = sf_build(&p, (SF_Options){0}); sf_set_observer((SF_Observer){0});
        if (r == SF_ERROR) { FAIL("det scenario %d build error", scenario); continue; }
        starts = 0; sf_set_observer((SF_Observer){.event = on_event});
        SF_Result nr = sf_build(&p, (SF_Options){0}); sf_set_observer((SF_Observer){0});
        if (nr != SF_REUSED || starts != 0) FAIL("det scenario %d noop result=%d starts=%u", scenario, (int)nr, starts);
        assert(sf_mkdirs("oracle/src")); copy_sources("oracle");
        assert(sf_chdir("oracle")); SF_Profile op = build_profile(tasks, n, steps);
        SF_Result orr = sf_build(&op, (SF_Options){0}); assert(sf_chdir(".."));
        if (orr == SF_ERROR) { FAIL("det scenario %d clean oracle error", scenario); continue; }
        for (int i = 0; i < n; i++) {
            Bytes a = read_file_bytes(tasks[i].out); char cp[64]; snprintf(cp, sizeof cp, "oracle/%s", tasks[i].out); Bytes b = read_file_bytes(cp);
            if (a.n != b.n || memcmp(a.b, b.b, a.n)) {
                fprintf(stderr, "  incremental n=%zu bytes=", a.n); for (size_t x = 0; x < a.n; x++) fprintf(stderr, "%02x", a.b[x]);
                fprintf(stderr, "\n  clean       n=%zu bytes=", b.n); for (size_t x = 0; x < b.n; x++) fprintf(stderr, "%02x", b.b[x]);
                fprintf(stderr, "\n  task key=%d\n", tasks[i].key);
                FAIL("det scenario %d output %d differs from clean", scenario, i);
            }
        }
        assert(sf_remove_tree("oracle"));
    }
    assert(sf_chdir("..")); sf_remove_tree("det"); free(base);
    printf("deterministic scenarios: 7 ok\n");
}

static SF_Result observed_build(SF_Profile *p, SF_Options o, unsigned *starts_out) {
    starts = 0; sf_set_observer((SF_Observer){.event = on_event});
    SF_Result r = sf_build(p, o);
    sf_set_observer((SF_Observer){0});
    *starts_out = starts; return r;
}
static void assert_bytes(const char *p, const unsigned char *want, size_t n, const char *what) {
    Bytes got = read_file_bytes(p);
    if (got.n != n || memcmp(got.b, want, n)) FAIL("%s bytes differ", what);
}
static void extended_scenarios(void) {
    /* Multiple outputs: one producer publishes two files; consumers depend on
       distinct outputs. Repair/delete one output must regenerate consistently. */
    {
        sf_remove_tree("ext_multi"); assert(sf_mkdirs("ext_multi/src")); assert(sf_chdir("ext_multi"));
        Bytes src = { .n = 6 }; memcpy(src.b, "abcdef", 6); write_file_bytes("src/s0", &src);
        char *a0[] = {g_exe, "__helper", "split", "out/m0", "out/m1", "11", "src/s0", NULL};
        char *a1[] = {g_exe, "__helper", "map", "out/m2", "5", "out/m1", NULL};
        char *a2[] = {g_exe, "__helper", "map", "out/m3", "9", "out/m0", NULL};
        const char *in0[] = {"src/s0"};
        const char *in1[] = {"out/m1"};
        const char *in2[] = {"out/m0"};
        const char *out0[] = {"out/m0", "out/m1"};
        const char *out1[] = {"out/m2"};
        const char *out2[] = {"out/m3"};
        SF_Step st[] = {{a0,in0,1,out0,2,NULL},{a1,in1,1,out1,1,NULL},{a2,in2,1,out2,1,NULL}};
        SF_Profile p = {"src","state",st,3,2};
        unsigned starts = 0;
        if (observed_build(&p,(SF_Options){0},&starts) == SF_ERROR) FAIL("multi initial build");
        if (observed_build(&p,(SF_Options){0},&starts) != SF_REUSED || starts) FAIL("multi noop");
        Bytes want0 = read_file_bytes("out/m0"), want1 = read_file_bytes("out/m1"), want2 = read_file_bytes("out/m2"), want3 = read_file_bytes("out/m3");
        write_file_bytes("out/m1", &(Bytes){.n=1,.b={'X'}});
        if (observed_build(&p,(SF_Options){0},&starts) == SF_ERROR) FAIL("multi corrupt output repair");
        assert_bytes("out/m0", want0.b, want0.n, "multi m0 after corrupt m1");
        assert_bytes("out/m1", want1.b, want1.n, "multi m1 repair");
        assert_bytes("out/m2", want2.b, want2.n, "multi m2 after repair");
        assert_bytes("out/m3", want3.b, want3.n, "multi m3 after repair");
        assert(!remove("out/m0"));
        if (observed_build(&p,(SF_Options){0},&starts) == SF_ERROR) FAIL("multi missing output repair");
        assert_bytes("out/m0", want0.b, want0.n, "multi m0 after delete");
        assert_bytes("out/m1", want1.b, want1.n, "multi m1 after delete");
        if (observed_build(&p,(SF_Options){0},&starts) != SF_REUSED || starts) FAIL("multi noop after repair");
        Bytes src2 = { .n = 7 }; memcpy(src2.b, "uvwxyz!", 7); write_file_bytes("src/s0", &src2);
        if (observed_build(&p,(SF_Options){0},&starts) == SF_ERROR) FAIL("multi source edit");
        assert_bytes("out/m0", (unsigned char[7]){ 'u'^11,'v'^11,'w'^11,'x'^11,'y'^11,'z'^11,'!'^11 }, 7, "multi m0 source edit");
        if (observed_build(&p,(SF_Options){0},&starts) != SF_REUSED || starts) FAIL("multi final noop");
        assert(sf_chdir("..")); sf_remove_tree("ext_multi");
        printf("extended multi-output scenario: ok\n");
    }
    /* CONTENT projection: same-byte rewrite may reuse; content change executes. */
    {
        sf_remove_tree("ext_content"); assert(sf_mkdirs("ext_content/src")); assert(sf_chdir("ext_content"));
        char *a[] = {g_exe,"__helper","map","out/c","3","src/s0",NULL};
        const char *in[] = {"src/s0"}; const char *out[] = {"out/c"};
        SF_Step st = {a,in,1,out,1,NULL}; SF_Profile p = {"src","state",&st,1,1};
        static const SF_Projection row[] = {SF_CONTENT}; static const SF_Projection *rows[] = {row};
        SF_Options o = {.projection = rows}; unsigned starts = 0;
        Bytes s1={.n=5}; memcpy(s1.b,"hello",5); write_file_bytes("src/s0",&s1);
        if (observed_build(&p,o,&starts) == SF_ERROR) FAIL("content initial");
        sfz_pause(40); write_file_bytes("src/s0",&s1);
        SF_Result same = observed_build(&p,o,&starts);
        if (same != SF_REUSED || starts) FAIL("content same bytes did not reuse result=%d starts=%u", (int)same, starts);
        Bytes s2={.n=5}; memcpy(s2.b,"hellx",5); write_file_bytes("src/s0",&s2);
        if (observed_build(&p,o,&starts) != SF_EXECUTED) FAIL("content change did not execute");
        unsigned char want[5]; for(int i=0;i<5;i++) want[i]=(unsigned char)(s2.b[i]^3); assert_bytes("out/c",want,5,"content projection output");
        assert(sf_chdir("..")); sf_remove_tree("ext_content");
        printf("extended CONTENT projection scenario: ok\n");
    }
    /* EXISTS projection: content changes are deliberately irrelevant; product
       corruption still forces regeneration. */
    {
        sf_remove_tree("ext_exists"); assert(sf_mkdirs("ext_exists/src")); assert(sf_chdir("ext_exists"));
        char *a[] = {g_exe,"__helper","map","out/e","7","src/s0",NULL};
        const char *in[] = {"src/s0"}; const char *out[] = {"out/e"};
        SF_Step st = {a,in,1,out,1,NULL}; SF_Profile p = {"src","state",&st,1,1};
        static const SF_Projection row[] = {SF_EXISTS}; static const SF_Projection *rows[] = {row};
        SF_Options o = {.projection = rows}; unsigned starts = 0;
        Bytes s1={.n=3}; memcpy(s1.b,"abc",3); write_file_bytes("src/s0",&s1);
        if (observed_build(&p,o,&starts) == SF_ERROR) FAIL("exists initial");
        assert_bytes("out/e",(unsigned char[]){'a'^7,'b'^7,'c'^7},3,"exists initial output");
        sfz_pause(40); Bytes s2={.n=4}; memcpy(s2.b,"NOPE",4); write_file_bytes("src/s0",&s2);
        if (observed_build(&p,o,&starts) != SF_REUSED || starts) FAIL("exists content change should reuse");
        assert_bytes("out/e",(unsigned char[]){'a'^7,'b'^7,'c'^7},3,"exists stale-by-contract output");
        Bytes bad={.n=1,.b={'!'}}; write_file_bytes("out/e",&bad);
        if (observed_build(&p,o,&starts) != SF_EXECUTED || starts != 1) FAIL("exists corrupt output should execute");
        assert_bytes("out/e",(unsigned char[]){'N'^7,'O'^7,'P'^7,'E'^7},4,"exists regenerated output");
        assert(sf_chdir("..")); sf_remove_tree("ext_exists");
        printf("extended EXISTS projection scenario: ok\n");
    }
    /* STAMP projection: a same-byte rewrite with a newer stamp invalidates. */
    {
        sf_remove_tree("ext_stamp"); assert(sf_mkdirs("ext_stamp/src")); assert(sf_chdir("ext_stamp"));
        char *a[] = {g_exe,"__helper","map","out/st","2","src/s0",NULL};
        const char *in[] = {"src/s0"}; const char *out[] = {"out/st"};
        SF_Step st = {a,in,1,out,1,NULL}; SF_Profile p = {"src","state",&st,1,1};
        static const SF_Projection row[] = {SF_STAMP}; static const SF_Projection *rows[] = {row};
        SF_Options o = {.projection = rows}; unsigned starts = 0;
        Bytes s1={.n=5}; memcpy(s1.b,"stamp",5); write_file_bytes("src/s0",&s1);
        if (observed_build(&p,o,&starts) == SF_ERROR) FAIL("stamp initial");
        sfz_pause(60); write_file_bytes("src/s0",&s1);
        SF_Result r = observed_build(&p,o,&starts);
        if (r != SF_EXECUTED || starts != 1) FAIL("stamp rewrite should execute result=%d starts=%u",(int)r,starts);
        assert(sf_chdir("..")); sf_remove_tree("ext_stamp");
        printf("extended STAMP projection scenario: ok\n");
    }
    /* Artifact cache: a fresh state/output can be restored from the shared
       cache without executing the task, and a later no-op still reuses. */
    {
        sf_remove_tree("ext_cache"); assert(sf_mkdirs("ext_cache/src")); assert(sf_chdir("ext_cache"));
        char *a[] = {g_exe,"__helper","map","out/ca","6","src/s0",NULL};
        const char *in[] = {"src/s0"}; const char *out[] = {"out/ca"};
        SF_Step st = {a,in,1,out,1,NULL}; SF_Profile p = {"src","stateA",&st,1,1};
        SF_Options o = {.cache = true, .cache_dir = "cache", .bytes = out, .nbytes = 1}; unsigned starts = 0;
        Bytes s1={.n=6}; memcpy(s1.b,"cache!",6); write_file_bytes("src/s0",&s1);
        if (observed_build(&p,o,&starts) == SF_ERROR) FAIL("cache cold build");
        unsigned char want[6]; for(int i=0;i<6;i++) want[i]=(unsigned char)(s1.b[i]^6);
        assert_bytes("out/ca",want,6,"cache cold output");
        assert(!remove("out/ca"));
        p.state = "stateB";
        SF_Result r = observed_build(&p,o,&starts);
        if (r == SF_ERROR || starts != 0) FAIL("cache restore result=%d starts=%u",(int)r,starts);
        assert_bytes("out/ca",want,6,"cache restored output");
        r = observed_build(&p,o,&starts);
        if (r != SF_REUSED || starts != 0) FAIL("cache noop result=%d starts=%u",(int)r,starts);
        assert(sf_chdir("..")); sf_remove_tree("ext_cache");
        printf("extended shared cache restore scenario: ok\n");
    }
    printf("extended scenarios complete errors=%d\n", errors);
}

static void model_run(int seeds, int max_steps) {
    int total = 0, noops = 0, oracles = 0;
    for (int seed = 1; seed <= seeds; seed++) {
        rng_state = 0x1234567u * (unsigned)seed + 0x9e3779b9u;
        char root[48]; snprintf(root, sizeof root, "model_%d", seed);
        sf_remove_tree(root); assert(sf_mkdirs(root));
        assert(sf_chdir(root));
        assert(sf_mkdirs("src"));
        for (int s = 0; s < NSRC; s++) { make_source(s); char pth[32]; snprintf(pth, sizeof pth, "src/s%d", s); write_file_bytes(pth, &source_bytes[s]); }
        Task tasks[MAX_TASKS]; SF_Step steps[MAX_TASKS]; memset(tasks, 0, sizeof tasks); memset(steps, 0, sizeof steps);
        int n = 4 + (int)(rnd() % (MAX_TASKS - 3));
        for (int i = 0; i < n; i++) {
            Task *t = tasks + i;
            t->nin = 1 + (int)(rnd() % (unsigned)MAX_IN);
            t->key = (int)(rnd() % 31);
            snprintf(t->out, sizeof t->out, "out/t%d", i);
            for (int j = 0; j < t->nin; j++) {
                int choices = NSRC + i;
                int c = (int)(rnd() % (unsigned)choices);
                t->in[j] = c < NSRC ? -(c + 1) : (c - NSRC);
            }
        }
        SF_Profile p = build_profile(tasks, n, steps);
        SF_Result r = sf_build(&p, (SF_Options){0});
        total++;
        if (r == SF_ERROR) { FAIL("seed %d initial build", seed); }
        for (int step = 0; step < max_steps && errors == 0; step++) {
            int action = (int)(rnd() % 6);
            if (action == 0 || action == 1) {
                int s = (int)(rnd() % NSRC);
                if (action == 0) make_source(s); /* edit content/size */
                /* action 1 rewrites identical bytes: touch/rewrite */
                char pth[32]; snprintf(pth, sizeof pth, "src/s%d", s); write_file_bytes(pth, &source_bytes[s]);
            } else if (action == 2) {
                int ti = (int)(rnd() % (unsigned)n); char pth[64]; snprintf(pth, sizeof pth, "%s", tasks[ti].out); remove(pth);
            } else if (action == 3) {
                int ti = (int)(rnd() % (unsigned)n); char pth[64]; snprintf(pth, sizeof pth, "%s", tasks[ti].out);
                Bytes b = read_file_bytes(pth); if (b.n) b.b[0] ^= 0x5a; else { b.n = 1; b.b[0] = 0x5a; }
                write_file_bytes(pth, &b);
            } else if (action == 4) {
                int ti = (int)(rnd() % (unsigned)n); tasks[ti].key ^= 1 + (int)(rnd() % 7);
            } else {
                int ti = (int)(rnd() % (unsigned)n); tasks[ti].key += 1;
            }
            p = build_profile(tasks, n, steps);
            starts = 0; sf_set_observer((SF_Observer){.event = on_event});
            r = sf_build(&p, (SF_Options){0}); sf_set_observer((SF_Observer){0});
            total++;
            if (r == SF_ERROR) { FAIL("seed %d step %d action %d incremental error", seed, step, action); break; }
            /* Immediate no-op after an accepted build must do nothing. */
            starts = 0; sf_set_observer((SF_Observer){.event = on_event});
            SF_Result nr = sf_build(&p, (SF_Options){0}); sf_set_observer((SF_Observer){0});
            noops++;
            if (nr != SF_REUSED || starts != 0) { FAIL("seed %d step %d noop result=%d starts=%u", seed, step, (int)nr, starts); break; }
            /* Fresh clean oracle: only current sources, no state/products reused. */
            assert(sf_mkdirs("oracle/src")); copy_sources("oracle");
            assert(sf_chdir("oracle")); SF_Profile op = build_profile(tasks, n, steps);
            SF_Result orr = sf_build(&op, (SF_Options){0}); assert(sf_chdir(".."));
            if (orr == SF_ERROR) { FAIL("seed %d step %d clean oracle error", seed, step); break; }
            oracles++;
            for (int i = 0; i < n; i++) {
                Bytes a = read_file_bytes(tasks[i].out); char cp[80]; snprintf(cp, sizeof cp, "oracle/%s", tasks[i].out); Bytes b = read_file_bytes(cp);
                if (a.n != b.n || memcmp(a.b, b.b, a.n)) { FAIL("seed %d step %d action %d output %s differs", seed, step, action, tasks[i].out); break; }
            }
            assert(sf_remove_tree("oracle"));
        }
        assert(sf_chdir("..")); sf_remove_tree(root);
    }
    printf("model differential: seeds=%d steps=%d incremental_builds=%d noops_checked=%d clean_oracles=%d errors=%d\n",
           seeds, max_steps, total, noops, oracles, errors);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    assert(argc >= 2);
    if (!strcmp(argv[1], "__helper")) return helper(argc, argv);
    g_exe = argv[0];
    sf_set_log(SF_LOG_QUIET);
    deterministic_scenarios();
    extended_scenarios();
    int seeds = argc > 1 ? atoi(argv[1]) : 10, steps = argc > 2 ? atoi(argv[2]) : 15;
    model_run(seeds, steps);
    if (errors) { printf("DIFFERENTIAL FAILED errors=%d\n", errors); return 1; }
    printf("DIFFERENTIAL ORACLE OK\n");
    return 0;
}
