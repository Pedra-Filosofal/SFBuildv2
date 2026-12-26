/- Checkpoint publication and recovery abstraction.
   Explicit assumptions about OS primitives:
   * create/write/fsync a private temporary may fail or produce a torn temporary;
   * the main checkpoint path is changed only by one atomic replace (rename);
   * replace either succeeds completely (new complete file) or leaves the old
     primary path intact; there is no observable intermediate primary state;
   * crash releases process locks; leftover temp files are ignored by readers;
   * after rename before directory fsync a crash yields either old or new
     complete primary (filesystem-dependent), both are recoverable.
   The model proves no torn/private temporary can be selected as accepted. -/
namespace Checkpoint

inductive Version | old | new
  deriving DecidableEq, Repr, Inhabited

inductive TempStatus | absent | torn | synced
  deriving DecidableEq, Repr, Inhabited

structure Disk where
  primary : Version
  temp : TempStatus
  deriving DecidableEq, Repr, Inhabited

def initial : Disk := { primary := .old, temp := .absent }

inductive CrashPoint
  | beforeTemp          -- failure before a complete temp exists
  | tornTempCrash       -- crash during write leaves at most private garbage
  | tempSyncedNoRename  -- crash after fsync before atomic replace
  | replaceFailed       -- rename syscall reports failure, primary unchanged
  | afterReplace        -- crash after atomic replace, before dir fsync/ack
  deriving DecidableEq, Repr, Inhabited

/-- Observable disk state after publication attempt crashing at a point. -/
def attempt : CrashPoint → Disk
  | .beforeTemp => initial
  | .tornTempCrash => { primary := .old, temp := .torn }
  | .tempSyncedNoRename => { primary := .old, temp := .synced }
  | .replaceFailed => { primary := .old, temp := .synced }
  | .afterReplace => { primary := .new, temp := .absent }

/-- Recovery uses only the primary path. Leftover temp garbage is never selected. -/
def recoveredVersion (d : Disk) : Version := d.primary

theorem recovered_always_complete (c : CrashPoint) :
    recoveredVersion (attempt c) = .old ∨ recoveredVersion (attempt c) = .new := by
  cases c <;> simp [recoveredVersion, attempt, initial]

theorem crash_before_replace_recovers_old :
    ∀ c : CrashPoint, (c = .beforeTemp ∨ c = .tornTempCrash ∨
      c = .tempSyncedNoRename ∨ c = .replaceFailed) →
      recoveredVersion (attempt c) = .old := by
  intro c h; rcases h with rfl | rfl | rfl | rfl <;> rfl

theorem torn_temp_is_ignored :
    recoveredVersion (attempt .tornTempCrash) = .old := rfl

theorem leftover_synced_temp_is_ignored :
    recoveredVersion (attempt .tempSyncedNoRename) = .old := rfl

theorem crash_after_replace_recovers_new :
    recoveredVersion (attempt .afterReplace) = .new := rfl

/-- A failed replace is not allowed to damage the old primary. -/
theorem failed_replace_preserves_old :
    recoveredVersion (attempt .replaceFailed) = .old := rfl

/-- Directory-fsync crash ambiguity: the two permitted observations are both
complete accepted versions; no partial version is in the state space. -/
inductive RecoveryObservation | oldComplete | newComplete
  deriving DecidableEq, Repr, Inhabited

def afterReplaceBeforeDirSync : Disk → RecoveryObservation
  | { primary := .old, .. } => .oldComplete
  | { primary := .new, .. } => .newComplete

theorem dirfsync_ambiguity_only_complete (d : Disk)
    (h : d.primary = .old ∨ d.primary = .new) :
    afterReplaceBeforeDirSync d = .oldComplete ∨ afterReplaceBeforeDirSync d = .newComplete := by
  cases d with
  | mk p t => cases p <;> simp_all [afterReplaceBeforeDirSync]

/-- If old evidence is invalidated by input changes and the new result is ready,
recovery before rename must retry the build, while recovery after rename may
accept the new checkpoint. This is a policy statement over the same states. -/
def mayAcceptNewEvidence : CrashPoint → Bool
  | .afterReplace => true
  | _ => false

theorem only_published_new_checkpoint_is_acceptable :
    ∀ c : CrashPoint, mayAcceptNewEvidence c = true → c = .afterReplace := by
  intro c h; cases c <;> simp [mayAcceptNewEvidence] at h ⊢

end Checkpoint
