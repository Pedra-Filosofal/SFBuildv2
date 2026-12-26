import BuildKernel
open BuildKernel

def reasonName : Reason → String
  | .missing => "missing"
  | .stale => "stale"
  | .match => "match"
  | .changed => "changed"

def bit (b : Bool) : String := if b then "1" else "0"

def main : IO Unit := do
  for complete in [false, true] do
    for stale in [false, true] do
      for actionEq in [false, true] do
        for resultEq in [false, true] do
          let e : Evidence := { complete := complete, stale := stale,
                                actionEq := actionEq, resultEq := resultEq }
          IO.println s!"REUSE {bit complete} {bit stale} {bit actionEq} {bit resultEq} {reasonName (reuseReason e)} {bit (reused e)}"
  let nats := [0, 1, 2]
  let vals : List Value :=
    [false, true].flatMap fun present =>
      nats.flatMap fun stamp => nats.map fun digest => { stamp := stamp, digest := digest, present := present }
  let projections : List (String × Projection) :=
    [("content", .content), ("stamp", .stamp), ("exists", .exists),
     ("default_bytes", defaultProjection true), ("default_nonbytes", defaultProjection false)]
  for (name, p) in projections do
    for before in vals do
      for after in vals do
        let equal := observe p before == observe p after
        IO.println s!"PROJ {name} {before.stamp} {before.digest} {bit before.present} {after.stamp} {after.digest} {bit after.present} {bit equal}"
