/* Reads oracle test vectors on stdin and prints observable outcomes of the C core.
   BEGIN history rOk rRes iComplete qReuse iInputs
   MAINT history hasQ hasP rOk rRes iComplete qReuse iInputs pOk rAfterOk rAfterSel qStable iAfter */
#define SF_BUILD_IMPLEMENTATION
#include "../../sf_build_v2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static int live, releases, p_calls, r_calls, next_id;
static int rOk0, rSel0, rOk1, rSel1, iComp, qReuse, iInputs, pOk, qStable, iAfter;
static SF_Verdict V(int t) { SF_Verdict v = {(SF_Truth)t, 0, 0}; return v; }
static void *tok(int id) { if (!id) return NULL; live++; return (void *)(uintptr_t)(++next_id); }
static bool R(void *S, void **out) { (void)S; if (r_calls++ == 0) { *out = tok(rSel0); return rOk0; } *out = tok(rSel1); return rOk1; }
static SF_Verdict I(const void *r, SF_Contract k) { assert(r); return V(k == SF_INPUTS ? iInputs : ((uintptr_t)r == 1 ? iComp : iAfter)); }
static SF_Verdict Q(const void *a, const void *b, SF_Relation rel) { assert(a && b); return V(rel == SF_REUSE ? qReuse : rel == SF_STABLE ? qStable : SF_TRUE); }
static bool P(void *S) { (void)S; p_calls++; return pOk; }
static void rel(void *r) { assert(r); live--; releases++; }
int main(void) {
    char op[16];
    while (scanf("%15s", op) == 1) {
        live = releases = p_calls = r_calls = next_id = 0;
        SF sf = {0, R, I, Q, P, rel};
        if (!strcmp(op, "BEGIN")) {
            int history; assert(scanf("%d %d %d %d %d %d", &history, &rOk0, &rSel0, &iComp, &qReuse, &iInputs) == 6);
            SF_Transition t = {0}; SF_Result k = sf_begin(&t, &sf, history ? (void *)1 : NULL);
            printf("BEGIN %d %d %d %d %d\n", (int)k, (int)t.phase, live, releases, p_calls);
        } else {
            int history, hasQ, hasP, afterOk, afterSel; assert(scanf("%d %d %d %d %d %d %d %d %d %d %d %d %d", &history, &hasQ, &hasP, &rOk0, &rSel0, &iComp, &qReuse, &iInputs, &pOk, &afterOk, &afterSel, &qStable, &iAfter) == 13);
            rOk1 = afterOk; rSel1 = afterSel; if (!hasQ) sf.Q = NULL; if (!hasP) sf.P = NULL;
            void *out = NULL; SF_Result k = sf_maintain(&sf, history ? (void *)1 : NULL, &out);
            printf("MAINT %d %d %d %d %d %d\n", (int)k, out != NULL, live, releases - (out != NULL ? 0 : 0), p_calls, 0);
        }
    }
    return 0;
}
