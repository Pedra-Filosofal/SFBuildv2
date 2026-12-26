/- Domain build-decision kernel (pure, constructive Lean proofs).
   This mirrors the evidence predicates used by sfz_fingerprint_project,
   sfz_reuse_reason and the post-producer reinspection path in the specialized
   engine. It is a specification/refinement target, not an extraction of C. -/
namespace BuildKernel

inductive Projection | content | stamp | exists
  deriving DecidableEq, Repr, Inhabited

structure Value where
  stamp : Nat
  digest : Nat
  present : Bool
  deriving DecidableEq, Repr, Inhabited

/-- Value carried into an action/result digest by one declared projection. -/
def observe : Projection → Value → Nat
  | .content, v => if v.present then v.digest else v.stamp
  | .stamp, v => v.stamp
  | .exists, v => if v.present then 1 else v.stamp

def defaultProjection (isBytes : Bool) : Projection :=
  if isBytes then .content else .stamp

def changed (p : Projection) (before after : Value) : Bool :=
  observe p before != observe p after

/-- A projected input matches history exactly when the selected observation is equal. -/
theorem changed_iff (p : Projection) (before after : Value) :
    changed p before after = true ↔ observe p before ≠ observe p after := by
  simp [changed]

/-- Each projection certifies independence of the omitted properties. -/
theorem content_present_ignores_stamp :
    ∀ (stamp₁ stamp₂ digest : Nat),
      observe .content { stamp := stamp₁, digest := digest, present := true } =
      observe .content { stamp := stamp₂, digest := digest, present := true } := by
  intro _ _ _; rfl

theorem content_absent_uses_stamp (stamp digest : Nat) :
    observe .content { stamp := stamp, digest := digest, present := false } = stamp := rfl

theorem stamp_ignores_digest (stamp : Nat) :
    ∀ (digest₁ digest₂ : Nat) (present : Bool),
      observe .stamp { stamp := stamp, digest := digest₁, present := present } =
      observe .stamp { stamp := stamp, digest := digest₂, present := present } := by
  intro _ _ _; rfl

theorem exists_present_ignores_digest_and_stamp :
    ∀ (stamp₁ stamp₂ digest₁ digest₂ : Nat),
      observe .exists { stamp := stamp₁, digest := digest₁, present := true } =
      observe .exists { stamp := stamp₂, digest := digest₂, present := true } := by
  intro _ _ _ _; rfl

theorem exists_absent_uses_stamp (stamp digest : Nat) :
    observe .exists { stamp := stamp, digest := digest, present := false } = stamp := rfl

theorem exists_changes_only_on_presence (stamp : Nat) (digest : Nat) (h : stamp ≠ 1) :
    observe .exists { stamp := stamp, digest := digest, present := true } ≠
    observe .exists { stamp := stamp, digest := digest, present := false } := by
  simpa [observe] using Ne.symm h

theorem default_bytes_uses_content (digest : Nat) (stamp : Nat) :
    observe (defaultProjection true) { stamp := stamp, digest := digest, present := true } = digest := rfl

theorem default_nonbytes_uses_stamp (digest : Nat) (stamp : Nat) :
    observe (defaultProjection false) { stamp := stamp, digest := digest, present := true } = stamp := rfl

/-- Evidence used by the build reuse gate. -/
structure Evidence where
  complete : Bool
  stale : Bool
  actionEq : Bool
  resultEq : Bool
  deriving DecidableEq, Repr, Inhabited

inductive Reason | missing | stale | match | changed
  deriving DecidableEq, Repr, Inhabited

/-- Mirror of sfz_reuse_reason: completeness, staleness, then action/result identity. -/
def reuseReason (e : Evidence) : Reason :=
  if !e.complete then .missing
  else if e.stale then .stale
  else if e.actionEq && e.resultEq then .match
  else .changed

def reused (e : Evidence) : Bool := reuseReason e == .match

theorem reuse_iff (e : Evidence) :
    reused e = true ↔ e.complete = true ∧ e.stale = false ∧
      e.actionEq = true ∧ e.resultEq = true := by
  cases e with
  | mk complete stale actionEq resultEq =>
    cases complete <;> cases stale <;> cases actionEq <;> cases resultEq <;>
      simp [reused, reuseReason]

theorem missing_prevents_reuse (e : Evidence) (h : e.complete = false) : reused e = false := by
  simp [reused, reuseReason, h]

theorem stale_prevents_reuse (e : Evidence) (h : e.stale = true) : reused e = false := by
  cases hr : reused e with
  | false => rfl
  | true => have := (reuse_iff e).mp hr; simp [h] at this

theorem changed_action_prevents_reuse (e : Evidence) (h : e.actionEq = false) : reused e = false := by
  cases hr : reused e with
  | false => rfl
  | true => have := (reuse_iff e).mp hr; simp [h] at this

theorem changed_result_prevents_reuse (e : Evidence) (h : e.resultEq = false) : reused e = false := by
  cases hr : reused e with
  | false => rfl
  | true => have := (reuse_iff e).mp hr; simp [h] at this

theorem matched_evidence_reuses (e : Evidence) (hc : e.complete = true)
    (hs : e.stale = false) (ha : e.actionEq = true) (hr : e.resultEq = true) : reused e = true := by
  apply (reuse_iff e).mpr; exact ⟨hc, hs, ha, hr⟩

/-- An action identity is equal only when configuration is equal and all declared
input projections are unchanged (for the one-input view; extends by conjunction
for a finite input list). -/
def actionMatches (configEq : Bool) (p : Projection) (before after : Value) : Bool :=
  configEq && !(changed p before after)

theorem actionMatches_iff (configEq : Bool) (p : Projection) (before after : Value) :
    actionMatches configEq p before after = true ↔
      configEq = true ∧ observe p before = observe p after := by
  simp [actionMatches, changed]

/-- Consumer after a producer finishes: an invalidated relation is re-examined
with fresh complete/action/result evidence. This is the early-cutoff path. -/
structure Consumer where
  invalidated : Bool
  evidence : Evidence

def consumerReason (c : Consumer) : Reason := reuseReason c.evidence

def consumerMustRun (c : Consumer) : Bool := !reused c.evidence

/-- A producer that ran did not change the consumer's projected input: the edge
never invalidates it, so a previously matching consumer stays reusable. -/
theorem equivalent_producer_causes_early_cutoff (e : Evidence)
    (hc : e.complete = true) (hs : e.stale = false) (ha : e.actionEq = true) (hr : e.resultEq = true) :
    consumerReason { invalidated := false, evidence := e } = .match ∧
    consumerMustRun { invalidated := false, evidence := e } = false := by
  have h := matched_evidence_reuses e hc hs ha hr
  exact ⟨by simpa [consumerReason, reused] using h,
         by simp [consumerMustRun, h]⟩

/-- If post-producer observation is complete, non-stale and matches history,
   reinspection accepts it (reuse) rather than executing again. -/
theorem matching_reinspection_reuses (e : Evidence) (hc : e.complete = true)
    (hs : e.stale = false) (ha : e.actionEq = true) (hr : e.resultEq = true) :
    reused e = true := matched_evidence_reuses e hc hs ha hr

/-- Any falsified gate forces execution/rejection of reuse. -/
theorem mismatching_reinspection_must_run (e : Evidence)
    (h : ¬(e.complete = true ∧ e.stale = false ∧ e.actionEq = true ∧ e.resultEq = true)) :
    reused e = false := by
  cases hb : reused e with
  | false => rfl
  | true => exact absurd ((reuse_iff e).mp hb) h

end BuildKernel
