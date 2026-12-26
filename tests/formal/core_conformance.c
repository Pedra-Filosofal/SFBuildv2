/* C conformance harness for the generic SF core with ghost ownership counters. */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>

typedef struct Token { int id; } Token;
static int live, releases, p_calls, r_after_calls;
static bool r_before_ok, r_after_ok, p_ok;
static Token *last_before, *last_after;
static SF_Truth i_complete, i_after_complete, i_inputs, q_reuse, q_stable;

static Token *token_new(int id) { Token *t = malloc(sizeof *t); assert(t); t->id = id; live++; return t; }
static bool R(void *S, void **out) {
    (void)S;
    if (r_after_calls++ == 0) {
        last_before = r_before_ok ? token_new(1) : token_new(2); /* partial even on failure */
        *out = last_before;
        return r_before_ok;
    }
    if (!r_after_ok) return false;
    last_after = token_new(3);
    *out = last_after;
    return true;
}
static SF_Verdict V(SF_Truth t) { return (SF_Verdict){t, 0, 0}; }
static SF_Verdict I(const void *r, SF_Contract k) {
    assert(r);
    if (k != SF_COMPLETE) return V(i_inputs);
    return V(r == last_before ? i_complete : i_after_complete);
}
static SF_Verdict Q(const void *a, const void *b, SF_Relation rel) {
    assert(a && b);
    if (rel == SF_REUSE) return V(q_reuse);
    if (rel == SF_STABLE) return V(q_stable);
    (void)i_after_complete;
    return V(SF_TRUE);
}
static bool P(void *S) { (void)S; p_calls++; return p_ok; }
static void release_out(void *r) { assert(r); live--; releases++; free(r); }
static void reset(void) {
    live = releases = p_calls = r_after_calls = 0;
    last_before = last_after = NULL;
    r_before_ok = r_after_ok = p_ok = true;
    i_complete = i_after_complete = i_inputs = q_reuse = q_stable = SF_TRUE;
}
static SF make_sf(void *S) { return (SF){S, R, I, Q, P, release_out}; }

int main(void) {
    int object;
    SF sf = make_sf(&object);
    SF_Transition t = {0};

    /* Regression: missing Q must be rejected at begin, never return READY. */
    reset();
    SF no_q = sf; no_q.Q = NULL;
    t = (SF_Transition){0};
    assert(sf_begin(&t, &no_q, NULL) == SF_ERROR && t.phase == SF_IDLE && live == 0);
    assert(!sf_start(&t));

    /* R false with partial residual: released exactly once, rejected. */
    reset(); r_before_ok = false;
    t = (SF_Transition){0};
    assert(sf_begin(&t, &sf, NULL) == SF_ERROR && t.phase == SF_REJECTED && live == 0 && releases == 1);
    assert(sf_dispose(&t) && releases == 1);

    /* No history: I(COMPLETE)=TRUE still never reuses; READY grants one start. */
    reset(); i_complete = SF_TRUE; i_inputs = SF_TRUE; q_reuse = SF_TRUE; p_calls = 0;
    t = (SF_Transition){0};
    assert(sf_begin(&t, &sf, NULL) == SF_PENDING && t.phase == SF_READY && p_calls == 0 && live == 1);
    assert(sf_start(&t) && t.phase == SF_RUNNING);
    assert(!sf_start(&t));                 /* single admission */
    assert(!sf_dispose(&t) && live == 1);  /* cannot dispose while running */
    void *taken = sf_take(&t);
    assert(taken == NULL && t.phase == SF_RUNNING && live == 1);
    assert(sf_collect(&t, true) == SF_EXECUTED);
    assert(t.phase == SF_ACCEPTED && t.residual == last_after && live == 1 && releases == 1);
    taken = sf_take(&t);
    assert(taken == last_after && t.phase == SF_IDLE && t.residual == NULL);
    release_out(taken);
    assert(live == 0 && releases == 2);

    /* History + affirmative Q: reuse without P, accepted residual disposed once. */
    reset(); q_reuse = SF_TRUE;
    t = (SF_Transition){0};
    assert(sf_begin(&t, &sf, &object) == SF_REUSED && t.phase == SF_ACCEPTED);
    assert(p_calls == 0 && live == 1 && releases == 0);
    assert(sf_dispose(&t) && live == 0 && releases == 1);
    assert(sf_dispose(&t) && releases == 1); /* already idle: no double release */

    /* History but reuse verdict UNKNOWN/FALSE: execute path, never REUSED. */
    for (int k = 0; k < 2; k++) {
        reset(); q_reuse = k ? SF_FALSE : SF_UNKNOWN;
        t = (SF_Transition){0};
        assert(sf_begin(&t, &sf, &object) == SF_PENDING && t.phase == SF_READY && live == 1);
        assert(sf_dispose(&t) && live == 0 && releases == 1);
    }
    /* Q EVAL_ERROR rejects and releases. */
    reset(); q_reuse = SF_EVAL_ERROR;
    t = (SF_Transition){0};
    assert(sf_begin(&t, &sf, &object) == SF_ERROR && t.phase == SF_REJECTED && live == 0 && releases == 1);
    assert(!sf_start(&t) && sf_collect(&t, true) == SF_ERROR && live == 0 && releases == 1);

    /* Maintain success: P once; old released once; caller receives new observation. */
    reset(); i_complete = SF_TRUE; i_inputs = SF_TRUE; i_after_complete = SF_TRUE; q_stable = SF_TRUE;
    void *out = (void *)1;
    assert(sf_maintain(&sf, NULL, &out) == SF_EXECUTED);
    assert(p_calls == 1 && out == last_after && live == 1 && releases == 1);
    release_out(out); assert(live == 0 && releases == 2);

    /* P false: both observations released once, error and NULL output. */
    reset(); p_ok = false; out = (void *)1;
    assert(sf_maintain(&sf, NULL, &out) == SF_ERROR);
    assert(p_calls == 1 && out == NULL && live == 0 && releases == 1 && last_after == NULL);

    /* Missing P: never start; pending residual disposed once. */
    reset(); SF no_p = sf; no_p.P = NULL; out = (void *)1;
    assert(sf_maintain(&no_p, NULL, &out) == SF_ERROR && out == NULL && live == 0 && releases == 1);

    /* Post-execution stability false: old and new released exactly once each. */
    reset(); q_stable = SF_FALSE;
    t = (SF_Transition){0};
    assert(sf_begin(&t, &sf, NULL) == SF_PENDING && sf_start(&t));
    assert(sf_collect(&t, true) == SF_ERROR);
    assert(t.phase == SF_REJECTED && t.residual == NULL && live == 0 && releases == 2 && p_calls == 0);
    assert(last_before != last_after);

    /* Post-execution I(COMPLETE) false: same release discipline. */
    reset(); i_after_complete = SF_FALSE; q_stable = SF_TRUE;
    t = (SF_Transition){0};
    assert(sf_begin(&t, &sf, NULL) == SF_PENDING && sf_start(&t));
    assert(sf_collect(&t, true) == SF_ERROR);
    assert(t.phase == SF_REJECTED && live == 0 && releases == 2);

    /* Query never calls P; PENDING transfers partial observation to caller. */
    reset(); p_calls = 0; out = NULL;
    assert(sf_query(&sf, NULL, &out) == SF_PENDING && out == last_before && p_calls == 0 && live == 1);
    release_out(out); assert(live == 0);
    /* Invalid collect on idle rejects nothing and releases nothing. */
    reset(); t = (SF_Transition){0};
    assert(sf_collect(&t, true) == SF_ERROR && live == 0 && releases == 0 && p_calls == 0);
    /* Result equality delegates only to Q, never P. */
    reset(); assert(sf_result_eq(&sf, &object, &object).truth == SF_TRUE && p_calls == 0 && live == 0);
    puts("core conformance OK");
    return 0;
}
