/- SF core reference model (executable specification).
   Residuals are abstract tokens (Bool = two distinguishable owners).
   Callbacks are environment responses; the model never invents a verdict.
   Events list release/callP for ownership and call-count properties. -/
namespace SFModel

inductive Truth | unknown | yes | no | evalError
  deriving DecidableEq, Repr, Inhabited
inductive Result | error | reused | executed | pending
  deriving DecidableEq, Repr, Inhabited
inductive Phase | idle | conditional | ready | running | accepted | rejected
  deriving DecidableEq, Repr, Inhabited
inductive Event | release (token : Bool) | callP
  deriving DecidableEq, Repr, Inhabited

open Truth Result Phase Event

structure Trans where
  residual : Option Bool := none
  phase : Phase := idle
  verdict : Truth := unknown
  deriving DecidableEq, Repr, Inhabited

structure BeginResp where
  rOk : Bool
  rRes : Option Bool
  iComplete : Truth
  qReuse : Truth
  iInputs : Truth
  deriving DecidableEq, Repr, Inhabited

structure CollectResp where
  rOk : Bool
  rAfter : Option Bool
  qStable : Truth
  iComplete : Truth
  deriving DecidableEq, Repr, Inhabited

structure BOut where
  res : Result
  st : Trans
  ev : List Event
  deriving DecidableEq, Repr, Inhabited

structure MOut where
  res : Result
  out : Option Bool
  st : Trans
  ev : List Event
  deriving DecidableEq, Repr, Inhabited

def rel : Option Bool → List Event
  | none => []
  | some n => [Event.release n]

def reject (t : Trans) (why : Truth) : Trans :=
  { residual := none, phase := rejected, verdict := why }

def canReuse (complete reuse : Truth) : Bool :=
  complete == yes && reuse == yes

/-- sf_begin after argument validation (a valid SF has R, I, Q, release). -/
def sfBegin (t : Trans) (history : Bool) (resp : BeginResp) : BOut :=
  if t.phase != idle then ⟨error, t, []⟩ else
  let t0 : Trans := { residual := resp.rRes, phase := idle, verdict := unknown }
  if (!resp.rOk) || resp.rRes.isNone then
    ⟨error, reject t0 evalError, rel resp.rRes⟩
  else
    let complete := resp.iComplete
    let v2 := if complete == yes then (if history then resp.qReuse else unknown) else complete
    if canReuse complete v2 then
      ⟨reused, { t0 with residual := resp.rRes, phase := accepted, verdict := v2 }, []⟩
    else if v2 == evalError then
      ⟨error, reject t0 v2, rel resp.rRes⟩
    else
      let inputs := resp.iInputs
      if inputs == unknown then
        ⟨pending, { t0 with residual := resp.rRes, phase := conditional, verdict := inputs }, []⟩
      else if inputs == yes then
        ⟨pending, { t0 with residual := resp.rRes, phase := ready, verdict := inputs }, []⟩
      else
        ⟨error, reject t0 inputs, rel resp.rRes⟩

def sfStart (t : Trans) (hasQ : Bool) : Bool × Trans :=
  if t.phase == ready && hasQ then (true, { t with phase := running }) else (false, t)

/-- sf_collect; `success` is P's boolean, resp describes R after effects and Q/I. -/
def sfCollect (t : Trans) (success : Bool) (resp : CollectResp) : BOut :=
  if t.phase != running then ⟨error, t, []⟩ else
  if success && resp.rOk && resp.rAfter.isSome then
    let v := resp.qStable
    let v := if v == yes then resp.iComplete else v
    if v == yes then
      ⟨executed, { t with residual := resp.rAfter, phase := accepted, verdict := v }, rel t.residual⟩
    else
      ⟨error, reject t v, rel resp.rAfter ++ rel t.residual⟩
  else
    ⟨error, reject t evalError, rel resp.rAfter ++ rel t.residual⟩

def sfDispose (t : Trans) : Bool × Trans × List Event :=
  if t.phase == running then (false, t, [])
  else (true, { residual := none, phase := idle, verdict := unknown }, rel t.residual)

def sfTake (t : Trans) : Option Bool × Trans :=
  if t.phase == running then (none, t) else (t.residual, { residual := none, phase := idle, verdict := unknown })

/-- sf_maintain. P is invoked once only when begin is pending and start succeeds. -/
def sfMaintain (t : Trans) (history hasQ hasP : Bool) (b : BeginResp)
    (pOk : Bool) (c : CollectResp) : MOut :=
  let bo := sfBegin t history b
  if bo.res == pending then
    if (!hasP) || !(sfStart bo.st hasQ).1 then
      let d := sfDispose bo.st
      ⟨error, none, d.2.1, bo.ev ++ d.2.2⟩
    else
      let started := (sfStart bo.st hasQ).2
      let co := sfCollect started pOk c
      let tk := sfTake co.st
      ⟨co.res, tk.1, tk.2, bo.ev ++ [callP] ++ co.ev⟩
  else
    let tk := sfTake bo.st
    ⟨bo.res, tk.1, tk.2, bo.ev⟩

/-- Query never receives/uses a P response and returns the taken residual. -/
def sfQuery (t : Trans) (history : Bool) (b : BeginResp) : MOut :=
  let bo := sfBegin t history b
  let tk := sfTake bo.st
  ⟨bo.res, tk.1, tk.2, bo.ev⟩

def resultEq (q : Truth) : Truth := q

def countRelease (tok : Bool) : List Event → Nat
  | [] => 0
  | Event.release n :: es => (if n == tok then 1 else 0) + countRelease tok es
  | Event.callP :: es => countRelease tok es

def countP : List Event → Nat
  | [] => 0
  | Event.callP :: es => 1 + countP es
  | Event.release _ :: es => countP es

/-! ## Safety properties, checked by exhaustive evaluation over the finite
callback-response domain. `start`, `dispose` and `take` are closed by the
Lean kernel's `decide`; the larger finite checkers still use `native_decide`
(trusted native evaluation). See tests/formal/README.md for the trust base. -/

def allTruth : List Truth := [unknown, yes, no, evalError]
def allPhase : List Phase := [idle, conditional, ready, running, accepted, rejected]
def allOptBool : List (Option Bool) := [none, some false, some true]
def allBool : List Bool := [false, true]
def allTrans : List Trans :=
  allPhase.flatMap fun ph => allTruth.flatMap fun v => allOptBool.map fun r =>
    { residual := r, phase := ph, verdict := v }
def allBeginResp : List BeginResp :=
  allBool.flatMap fun rOk => allOptBool.flatMap fun rRes => allTruth.flatMap fun ic =>
    allTruth.flatMap fun qr => allTruth.map fun ii =>
      { rOk := rOk, rRes := rRes, iComplete := ic, qReuse := qr, iInputs := ii }
def allCollectResp : List CollectResp :=
  allBool.flatMap fun rOk => allOptBool.flatMap fun rAfter => allTruth.flatMap fun qs =>
    allTruth.map fun ic => { rOk := rOk, rAfter := rAfter, qStable := qs, iComplete := ic }
def initialTrans : Trans := {}

def checkReuseAffirmative : Bool :=
  allTrans.all fun t => allBool.all fun h => allBeginResp.all fun b =>
    (sfBegin t h b).res != reused ||
      (b.iComplete == yes && b.qReuse == yes && h == true)

def checkRejectedBegin : Bool :=
  allTrans.all fun t => allBool.all fun h => allBeginResp.all fun b =>
    t.phase != idle || (sfBegin t h b).res != error ||
      ((sfBegin t h b).st.residual == none && (sfBegin t h b).st.phase == rejected)

def checkStartOnlyReady : Bool :=
  allTrans.all fun t => allBool.all fun q => (sfStart t q).1 != true || t.phase == ready

def checkCollectOnlyRunning : Bool :=
  allTrans.all fun t => allBool.all fun ok => allCollectResp.all fun r =>
    t.phase == running || sfCollect t ok r == { res := error, st := t, ev := [] }

def checkExecutedAffirmative : Bool :=
  allTrans.all fun t => allBool.all fun ok => allCollectResp.all fun r =>
    (sfCollect t ok r).res != executed ||
      (ok == true && r.rOk == true && r.rAfter.isSome == true && r.qStable == yes && r.iComplete == yes)

def checkExecutedRetainsNew : Bool :=
  allTrans.all fun t => allBool.all fun ok => allCollectResp.all fun r =>
    (sfCollect t ok r).res != executed ||
      ((sfCollect t ok r).st.phase == accepted && (sfCollect t ok r).st.residual == r.rAfter)

def checkCollectSuccessReleasesOldOnce : Bool :=
  allTrans.all fun t => allBool.all fun ok => allCollectResp.all fun r => allBool.all fun old =>
    t.residual != some old || (sfCollect t ok r).res != executed ||
      countRelease old (sfCollect t ok r).ev == 1

def checkCollectFailureReleasesEachOnce : Bool :=
  allTrans.all fun t => allBool.all fun ok => allCollectResp.all fun r => allBool.all fun old =>
    allBool.all fun after =>
      t.phase != running || old == after || t.residual != some old || r.rAfter != some after ||
        (sfCollect t ok r).res != error ||
        (countRelease old (sfCollect t ok r).ev == 1 && countRelease after (sfCollect t ok r).ev == 1)

def checkMaintainPOnlyAfterStart : Bool :=
  allBool.all fun history => allBool.all fun hasQ => allBool.all fun hasP =>
    allBeginResp.all fun b => allBool.all fun pOk => allCollectResp.all fun c =>
      countP (sfMaintain initialTrans history hasQ hasP b pOk c).ev == 0 ||
        ((sfBegin initialTrans history b).res == pending &&
         (sfStart (sfBegin initialTrans history b).st hasQ).1 == true)

def checkMaintainPAtMostOnce : Bool :=
  allBool.all fun history => allBool.all fun hasQ => allBool.all fun hasP =>
    allBeginResp.all fun b => allBool.all fun pOk => allCollectResp.all fun c =>
      countP (sfMaintain initialTrans history hasQ hasP b pOk c).ev <= 1

def checkMaintainNeverPending : Bool :=
  allBool.all fun history => allBool.all fun hasQ => allBool.all fun hasP =>
    allBeginResp.all fun b => allBool.all fun pOk => allCollectResp.all fun c =>
      (sfMaintain initialTrans history hasQ hasP b pOk c).res != pending

def checkMaintainErrorClean : Bool :=
  allBool.all fun history => allBool.all fun hasQ => allBool.all fun hasP =>
    allBeginResp.all fun b => allBool.all fun pOk => allCollectResp.all fun c =>
      let m := sfMaintain initialTrans history hasQ hasP b pOk c
      m.res != error || (m.out == none && m.st.residual == none)

def checkMaintainSuccessOwnsOutput : Bool :=
  allBool.all fun history => allBool.all fun hasQ => allBool.all fun hasP =>
    allBeginResp.all fun b => allBool.all fun pOk => allCollectResp.all fun c =>
      let m := sfMaintain initialTrans history hasQ hasP b pOk c
      (m.res != executed && m.res != reused) || (m.out.isSome == true && m.st.residual == none)

def checkQueryNeverP : Bool :=
  allTrans.all fun t => allBool.all fun history => allBeginResp.all fun b =>
    countP (sfQuery t history b).ev == 0

def checkDisposeRunningRefuses : Bool :=
  allTrans.all fun t => t.phase != running ||
    ((sfDispose t).1 == false && (sfDispose t).2.1 == t && (sfDispose t).2.2 == [])

def checkDisposeReleasesOnce : Bool :=
  allTrans.all fun t => allBool.all fun tok =>
    t.phase == running || t.residual != some tok ||
      ((sfDispose t).1 == true && (sfDispose t).2.1.residual == none &&
       countRelease tok (sfDispose t).2.2 == 1)

def checkTakeRunningRefuses : Bool :=
  allTrans.all fun t => t.phase != running || sfTake t == (none, t)

def checkRejected : Bool :=
  allTrans.all fun t => allBool.all fun ok => allBool.all fun hasQ => allCollectResp.all fun c =>
    t.phase != rejected ||
      ((sfStart t hasQ).1 == false && sfCollect t ok c == { res := error, st := t, ev := [] })

theorem reused_implies_affirmative : checkReuseAffirmative = true := by native_decide
theorem rejected_begin_clears_residual : checkRejectedBegin = true := by native_decide
theorem start_only_ready : checkStartOnlyReady = true := by decide
theorem collect_only_running : checkCollectOnlyRunning = true := by native_decide
theorem collect_executed_requires_affirmative : checkExecutedAffirmative = true := by native_decide
theorem collect_executed_retains_new : checkExecutedRetainsNew = true := by native_decide
theorem collect_success_releases_old_once : checkCollectSuccessReleasesOldOnce = true := by native_decide
theorem collect_failure_releases_each_token_once : checkCollectFailureReleasesEachOnce = true := by native_decide
theorem maintain_p_only_after_start : checkMaintainPOnlyAfterStart = true := by native_decide
theorem maintain_p_at_most_once : checkMaintainPAtMostOnce = true := by native_decide
theorem maintain_never_pending : checkMaintainNeverPending = true := by native_decide
theorem maintain_error_output_null_and_no_residual : checkMaintainErrorClean = true := by native_decide
theorem maintain_success_owns_output : checkMaintainSuccessOwnsOutput = true := by native_decide
theorem query_never_calls_p : checkQueryNeverP = true := by native_decide
theorem dispose_running_refuses_and_keeps_residual : checkDisposeRunningRefuses = true := by decide
theorem dispose_non_running_releases_once : checkDisposeReleasesOnce = true := by decide
theorem take_running_refuses : checkTakeRunningRefuses = true := by decide
theorem rejected_no_new_work : checkRejected = true := by native_decide
theorem result_eq_identity (q : Truth) : resultEq q = q := rfl

#eval (checkReuseAffirmative, checkRejectedBegin, checkStartOnlyReady, checkCollectOnlyRunning,
  checkExecutedAffirmative, checkExecutedRetainsNew, checkCollectSuccessReleasesOldOnce,
  checkCollectFailureReleasesEachOnce, checkMaintainPOnlyAfterStart, checkMaintainPAtMostOnce,
  checkMaintainNeverPending, checkMaintainErrorClean, checkMaintainSuccessOwnsOutput,
  checkQueryNeverP, checkDisposeRunningRefuses, checkDisposeReleasesOnce,
  checkTakeRunningRefuses, checkRejected)

end SFModel
