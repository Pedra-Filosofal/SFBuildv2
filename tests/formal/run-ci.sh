#!/usr/bin/env bash
# Reproducible Linux CI gate for the formal artifacts. Uses lean, cbmc, gcc,
# python3 from PATH; the workflow pins/downloads those exact versions.
set -euo pipefail
root=$(CDPATH='' cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/sf-formal.XXXXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
cd "$root"

echo '== Lean: SF core reference model =='
lean tests/formal/SFModel.lean
echo '== Lean: build-decision kernel (constructive) =='
lean tests/formal/BuildKernel.lean
echo '== Lean: checkpoint publication/recovery =='
lean tests/formal/Checkpoint.lean

echo '== C sfz_* decision kernel vs Lean BuildKernel =='
gcc -std=c11 -O2 -Wall -Wextra -Werror tests/formal/build_kernel_conformance.c -o "$work/build_kernel_conformance"
python3 tests/formal/run_build_kernel_conformance.py "$work/build_kernel_conformance" "$(command -v lean)"

echo '== GCC: C conformance + Python differential =='
gcc -std=c11 -O2 -Wall -Wextra -Werror tests/formal/core_conformance.c -o "$work/core_conformance"
"$work/core_conformance"
gcc -std=c11 -O2 tests/oracle/trace_runner.c -o "$work/trace_runner"
python3 tests/oracle/run_differential.py "$work/trace_runner"

echo '== CBMC: generic core safety assertions =='
python3 tests/cbmc/build_cbmc_harness.py "$work/cbmc_core_generated.c"
( cd "$work" && cbmc --gcc --function main --unwind 10 --unwinding-assertions cbmc_core_generated.c > cbmc.log )
tail -n 3 "$work/cbmc.log"
echo 'FORMAL CI GATE OK'
