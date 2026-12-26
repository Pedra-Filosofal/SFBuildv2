/* CBMC environment and assertions appended to the extracted SF core. */
typedef struct { int id; } Token;
static Token tokens[8];
static int next_token, live, releases[8], r_calls, p_calls;
static bool r_first_ok, r_after_ok, p_ok;
static int r_first_sel, r_after_sel; /* 0 = NULL, nonzero = allocate fresh */
static int i_before, i_after, i_inputs, q_reuse, q_stable;
static int modelS;

static bool nondet_bool(void) { bool b; return b; }
static int nondet_truth(void) { int v; __CPROVER_assume(v >= 0 && v <= 3); return v; }
static int nondet_small(void) { int v; __CPROVER_assume(v >= 0 && v <= 1); return v; }

static void reset_world(void) {
    next_token = live = r_calls = p_calls = 0;
    for (int i = 0; i < 8; i++) { releases[i] = 0; tokens[i].id = i + 1; }
}
static void *take_token(int sel) {
    if (!sel) return NULL;
    if (next_token >= 8) return NULL;
    live++;
    return &tokens[next_token++];
}
static bool R(void *S, void **out) {
    (void)S;
    if (r_calls++ == 0) { *out = take_token(r_first_sel); return r_first_ok; }
    *out = take_token(r_after_sel);
    return r_after_ok;
}
static SF_Verdict mk(int t) { SF_Verdict v = {(SF_Truth)t, 0, 0}; return v; }
static SF_Verdict I(const void *r, SF_Contract k) {
    assert(r);
    return mk(k == SF_INPUTS ? i_inputs : (r == &tokens[0] ? i_before : i_after));
}
static SF_Verdict Q(const void *a, const void *b, SF_Relation rel) {
    assert(a && b);
    if (rel == SF_REUSE) return mk(q_reuse);
    if (rel == SF_STABLE) return mk(q_stable);
    return mk((int)SF_TRUE);
}
static bool P(void *S) { (void)S; assert(p_calls == 0); p_calls++; return p_ok; }
static void release_cb(void *r) {
    assert(r);
    int idx = -1;
    for (int i = 0; i < next_token; i++) if (r == &tokens[i]) idx = i;
    assert(idx >= 0);
    assert(releases[idx] == 0);
    releases[idx] = 1;
    assert(live > 0);
    live--;
}
static void configure_begin(void) {
    r_first_ok = nondet_bool(); r_first_sel = nondet_small();
    i_before = nondet_truth(); i_after = nondet_truth(); i_inputs = nondet_truth();
    q_reuse = nondet_truth(); q_stable = nondet_truth(); p_ok = nondet_bool();
    r_after_ok = nondet_bool(); r_after_sel = nondet_small();
}
static SF make_sf(bool with_q, bool with_p) {
    SF s = {&modelS, R, I, Q, P, release_cb};
    if (!with_q) s.Q = NULL;
    if (!with_p) s.P = NULL;
    return s;
}

static void check_begin(void) {
    reset_world(); configure_begin();
    SF sf = make_sf(true, true);
    bool history = nondet_bool();
    SF_Transition t = {0};
    SF_Result k = sf_begin(&t, &sf, history ? &modelS : NULL);
    assert(p_calls == 0);
    if (k == SF_REUSED) {
        assert(history && i_before == SF_TRUE && q_reuse == SF_TRUE);
        assert(t.phase == SF_ACCEPTED && t.residual != NULL && live == 1);
    } else if (k == SF_PENDING) {
        assert(live == 1 && t.residual != NULL);
        if (i_inputs == SF_UNKNOWN) assert(t.phase == SF_CONDITIONAL);
        else { assert(i_inputs == SF_TRUE && t.phase == SF_READY); assert(sf_start(&t)); assert(t.phase == SF_RUNNING); assert(!sf_start(&t)); }
    } else {
        assert(k == SF_ERROR && t.phase == SF_REJECTED && t.residual == NULL && live == 0);
    }
    assert(live <= 1);
    for (int i = 0; i < next_token; i++) assert(releases[i] <= 1);
}

static void check_missing_q(void) {
    reset_world(); configure_begin();
    SF sf = make_sf(false, true);
    SF_Transition t = {0};
    assert(sf_begin(&t, &sf, NULL) == SF_ERROR);
    assert(t.phase == SF_IDLE && t.residual == NULL && live == 0 && r_calls == 0 && p_calls == 0);
}

static void check_collect(void) {
    reset_world(); configure_begin();
    SF sf = make_sf(true, true);
    SF_Transition t = {0};
    t.sf = &sf; t.phase = SF_RUNNING; t.residual = &tokens[0]; tokens[0].id = 1; live = 1; next_token = 1;
    r_calls = 1; /* collect's R is the "after" observation, not the initial one */
    bool success = nondet_bool();
    SF_Result k = sf_collect(&t, success);
    assert(p_calls == 0);
    assert(releases[0] == 1); /* old residual always released exactly once */
    if (k == SF_EXECUTED) {
        assert(success && r_after_ok && r_after_sel && q_stable == SF_TRUE && i_after == SF_TRUE);
        assert(t.phase == SF_ACCEPTED && t.residual == &tokens[1] && live == 1 && next_token == 2 && releases[1] == 0);
    } else {
        assert(k == SF_ERROR && t.phase == SF_REJECTED && t.residual == NULL && live == 0);
        for (int i = 0; i < next_token; i++) assert(releases[i] == 1);
    }
}

static void check_maintain(void) {
    reset_world(); configure_begin();
    SF sf = make_sf(true, nondet_bool());
    bool history = nondet_bool();
    void *out = &modelS;
    SF_Result k = sf_maintain(&sf, history ? &modelS : NULL, &out);
    assert(k != SF_PENDING);
    assert(p_calls <= 1);
    for (int i = 0; i < next_token; i++) assert(releases[i] <= 1);
    if (k == SF_REUSED) {
        assert(history && i_before == SF_TRUE && q_reuse == SF_TRUE && p_calls == 0);
        assert(out != NULL && live == 1);
    } else if (k == SF_EXECUTED) {
        assert(p_calls == 1 && p_ok);
        assert(out != NULL && live == 1 && out == &tokens[next_token - 1] && releases[next_token - 1] == 0);
    } else {
        assert(k == SF_ERROR && out == NULL && live == 0);
    }
}

static void check_query(void) {
    reset_world(); configure_begin();
    SF sf = make_sf(true, true);
    bool history = nondet_bool();
    void *out = NULL;
    SF_Result k = sf_query(&sf, history ? &modelS : NULL, &out);
    assert(p_calls == 0);
    if (k == SF_ERROR) assert(out == NULL && live == 0);
    else assert(out != NULL && live == 1);
    for (int i = 0; i < next_token; i++) assert(releases[i] <= 1);
}

static void check_dispose_take(void) {
    reset_world(); configure_begin();
    SF sf = make_sf(true, true);
    SF_Transition t = {0};
    t.sf = &sf; t.residual = &tokens[0]; tokens[0].id = 1; live = 1; next_token = 1;
    /* RUNNING: no release and no take. */
    t.phase = SF_RUNNING;
    assert(!sf_dispose(&t)); assert(live == 1 && releases[0] == 0);
    assert(sf_take(&t) == NULL && t.phase == SF_RUNNING && live == 1);
    /* READY: dispose releases once; second dispose does nothing. */
    t.phase = SF_READY;
    assert(sf_dispose(&t) && live == 0 && releases[0] == 1 && t.phase == SF_IDLE);
    assert(sf_dispose(&t) && releases[0] == 1);
    /* Query/take transfers ownership. */
    reset_world();
    r_first_ok = true; r_first_sel = 1; i_before = SF_FALSE; i_inputs = SF_TRUE;
    q_reuse = SF_FALSE;
    void *out = NULL;
    assert(sf_query(&sf, NULL, &out) == SF_PENDING);
    assert(out == &tokens[0] && live == 1 && releases[0] == 0);
    release_cb(out);
    assert(live == 0 && releases[0] == 1);
}

int main(void) {
    check_missing_q();
    check_begin();
    check_collect();
    check_maintain();
    check_query();
    check_dispose_take();
    return 0;
}
