"""Independent executable oracle + BFS state exploration + differential test vs C.
Run: python run_differential.py [trace_runner.exe]"""
import random, subprocess, sys
from pathlib import Path
UNKNOWN, TRUE, FALSE, EVAL = 0, 1, 2, 3
ERROR, REUSED, EXECUTED, PENDING = -1, 0, 1, 2
IDLE, CONDITIONAL, READY, RUNNING, ACCEPTED, REJECTED = range(6)

class World:
    def __init__(self): self.live = self.releases = self.p_calls = self.r_calls = 0
    def take(self, sel):
        if not sel: return None
        self.live += 1; return 1
    def release(self, tok):
        if tok is not None: self.live -= 1; self.releases += 1

def begin(w, history, rOk, rRes, iComp, qReuse, iInputs):
    # returns result, phase, residual
    if not rOk or rRes is None:
        w.release(rRes); return ERROR, REJECTED, None
    v = qReuse if (iComp == TRUE and history) else UNKNOWN if iComp == TRUE else iComp
    if iComp == TRUE and v == TRUE: return REUSED, ACCEPTED, rRes
    if v == EVAL:
        w.release(rRes); return ERROR, REJECTED, None
    if iInputs == TRUE and history is not None: pass
    if iInputs == UNKNOWN: return PENDING, CONDITIONAL, rRes
    if iInputs == TRUE: return PENDING, READY, rRes
    w.release(rRes); return ERROR, REJECTED, None

def collect(w, residual, success, rOk, rSel, qStable, iAfter):
    after = w.take(rSel) if success and rOk else w.take(rSel) if rOk else None
    # C calls R whenever success is true; R itself may return false with partial residual
    after = w.take(rSel) if success and rOk else (w.take(rSel) if success and not rOk else None)
    if success and rOk and after is not None:
        v = iAfter if qStable == TRUE else qStable
        if v == TRUE:
            w.release(residual); return EXECUTED, ACCEPTED, after
        w.release(after); w.release(residual); return ERROR, REJECTED, None
    if after is not None: w.release(after)
    w.release(residual); return ERROR, REJECTED, None

def maintain(v):
    w = World(); history, hasQ, hasP, rOk0, rSel0, iComp, qReuse, iInputs, pOk, aOk, aSel, qStable, iAfter = v
    r0 = w.take(rSel0) if rOk0 else (w.take(rSel0) if rSel0 else None)
    # R always writes take(sel), even when returning false
    if not rOk0 or r0 is None:
        w.release(r0); return (ERROR, 0, w.live, w.releases, w.p_calls)
    k, phase, residual = begin(w, bool(history), rOk0, r0, iComp, qReuse, iInputs)
    if k != PENDING:
        out = residual if phase == ACCEPTED else None
        if phase == ACCEPTED: w.live -= 1  # transferred to caller, not released
        return (k, int(out is not None), w.live + (1 if out is not None else 0) - (1 if out is not None else 0), w.releases, w.p_calls)
    if not hasP or phase != READY or not hasQ:
        if phase == READY and hasQ: pass
        w.release(residual); return (ERROR, 0, w.live, w.releases, w.p_calls)
    w.p_calls += 1
    w.r_calls = 1
    k, phase, residual2 = collect(w, residual, bool(pOk), aOk, aSel, qStable, iAfter)
    out = residual2 if k == EXECUTED else None
    if k == EXECUTED: w.live -= 1  # caller owns returned observation
    return (k, int(out is not None), w.live, w.releases, w.p_calls)

def expected_maint_line(v):
    # mirror C observable: k, out!=NULL, live (including returned out), releases by library, p_calls
    w = World(); history, hasQ, hasP, rOk0, rSel0, iComp, qReuse, iInputs, pOk, aOk, aSel, qStable, iAfter = v
    if not hasQ:
        return (ERROR, 0, 0, 0, 0)  # sf_begin rejects before calling R
    r0 = w.take(rSel0)  # R writes residual then returns rOk0
    if not rOk0 or r0 is None:
        w.release(r0); return (ERROR, 0, w.live, w.releases, w.p_calls)
    # emulate sfBegin with already-acquired r0
    complete = iComp; vv = qReuse if (complete == TRUE and history) else UNKNOWN if complete == TRUE else complete
    if complete == TRUE and vv == TRUE:
        return (REUSED, 1, w.live, w.releases, 0)  # out returned; live remains1
    if vv == EVAL:
        w.release(r0); return (ERROR, 0, w.live, w.releases, 0)
    if iInputs == UNKNOWN: phase, k = CONDITIONAL, PENDING
    elif iInputs == TRUE: phase, k = READY, PENDING
    else:
        w.release(r0); return (ERROR, 0, w.live, w.releases, 0)
    if not hasP or phase != READY or not hasQ:
        w.release(r0); return (ERROR, 0, w.live, w.releases, 0)
    w.p_calls += 1
    if pOk and aOk:
        after = w.take(aSel)  # R writes then returns true; aSel could 0 -> after null handled below
        if after is not None:
            val = iAfter if qStable == TRUE else qStable
            if val == TRUE:
                w.release(r0); return (EXECUTED, 1, w.live, w.releases, 1)
            w.release(after); w.release(r0); return (ERROR, 0, w.live, w.releases, 1)
        # after None: R true with null => error release old
        w.release(r0); return (ERROR, 0, w.live, w.releases, 1)
    if pOk and not aOk:
        after = w.take(aSel) if aSel else None
        if after is not None: w.release(after)
    w.release(r0); return (ERROR, 0, w.live, w.releases, 1)

def expected_begin_line(v):
    w = World(); history, rOk0, rSel0, iComp, qReuse, iInputs = v
    r0 = w.take(rSel0)
    if not rOk0 or r0 is None:
        w.release(r0); return (ERROR, REJECTED, w.live, w.releases, w.p_calls)
    complete = iComp; vv = qReuse if (complete == TRUE and history) else UNKNOWN if complete == TRUE else complete
    if complete == TRUE and vv == TRUE: return (REUSED, ACCEPTED, w.live, w.releases, w.p_calls)
    if vv == EVAL:
        w.release(r0); return (ERROR, REJECTED, w.live, w.releases, w.p_calls)
    if iInputs == UNKNOWN: return (PENDING, CONDITIONAL, w.live, w.releases, w.p_calls)
    if iInputs == TRUE: return (PENDING, READY, w.live, w.releases, w.p_calls)
    w.release(r0); return (ERROR, REJECTED, w.live, w.releases, w.p_calls)

def bfs():
    # Explore finite abstract states (live tokens 0..2, released count 0..2, phase, result/own)
    from collections import deque
    start = (IDLE, 0, 0, 0)  # phase, live, releases, p_calls
    seen = {start: 0}; q = deque([start]); edges = 0
    while q:
        ph, live, rel, pc = q.popleft(); d = seen[(ph, live, rel, pc)]
        for rOk in (0, 1):
            for sel in (0, 1):
                for history in (0, 1):
                    for ic in range(4):
                        for qr in range(4):
                            for ii in range(4):
                                res, nph, nlive, nrel, npc = expected_begin_line((history, rOk, sel, ic, qr, ii))
                                # abstract edge: record result/phase and ownership balance
                                st = (nph, nlive, nrel, npc)
                                edges += 1
                                if st not in seen:
                                    seen[st] = d + 1; q.append(st)
    return len(seen), edges

def main():
    here = Path(__file__).resolve().parent
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else here / "trace_runner.exe"
    rnd = random.Random(20261226)
    lines, expected = [], []
    # exhaustive begin truth/outcome grid (2*2*2*2*4*4*4 = 1024 cases with sel 0/1, actually 2048)
    for history in (0, 1):
        for rOk in (0, 1):
            for sel in (0, 1):
                for ic in range(4):
                    for qr in range(4):
                        for ii in range(4):
                            v = (history, rOk, sel, ic, qr, ii)
                            lines.append("BEGIN " + " ".join(map(str, v)))
                            expected.append("BEGIN " + " ".join(map(str, expected_begin_line(v))))
    # random longer maintain interactions
    for _ in range(4000):
        v = (rnd.randrange(2), rnd.randrange(2), rnd.randrange(2), rnd.randrange(2), rnd.randrange(2),
             rnd.randrange(4), rnd.randrange(4), rnd.randrange(4), rnd.randrange(2), rnd.randrange(2), rnd.randrange(2),
             rnd.randrange(4), rnd.randrange(4))
        lines.append("MAINT " + " ".join(map(str, v)))
        r = expected_maint_line(v)
        expected.append("MAINT %d %d %d %d %d 0" % r)
    proc = subprocess.run([str(exe)], input="\n".join(lines) + "\n", text=True, capture_output=True)
    if proc.returncode != 0:
        print("runner failed", proc.returncode, proc.stderr); return 1
    actual = proc.stdout.strip().splitlines()
    if len(actual) != len(expected):
        print("length mismatch", len(actual), len(expected)); return 1
    bad = [(lines[i], expected[i], actual[i]) for i in range(len(expected)) if expected[i] != actual[i]]
    print(f"differential cases={len(expected)} mismatches={len(bad)}")
    for b in bad[:5]: print("  input:", b[0], "\n  expected:", b[1], "\n  actual:  ", b[2])
    states, edges = bfs()
    print(f"oracle BFS finite abstract states={states} generated_begin_edges={edges}")
    return 0 if not bad else 1

if __name__ == "__main__":
    sys.exit(main())
