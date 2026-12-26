# Single permanent gate for the generic SF semantic core.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File C:\Dev\SFBuildv2\tools\run-formal-suite.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$leanHome = Join-Path $root 'toolchains\lean-4.37.1-windows\bin'
$cbmcHome = Join-Path $root 'toolchains\cbmc-6.11.0\bin'
$env:Path = "$leanHome;$cbmcHome;$env:Path"
function Check([string]$name, [scriptblock]$body) {
    Write-Host "== $name =="
    & $body
    if ($LASTEXITCODE -ne 0) { throw "$name failed (exit $LASTEXITCODE)" }
}
Check 'Lean formal model + 18 proofs' { & "$leanHome\lean.exe" (Join-Path $root 'tests\formal\SFModel.lean') }
Check 'Lean constructive build-decision kernel' { & "$leanHome\lean.exe" (Join-Path $root 'tests\formal\BuildKernel.lean') }
Check 'Lean checkpoint publication/recovery' { & "$leanHome\lean.exe" (Join-Path $root 'tests\formal\Checkpoint.lean') }
Check 'C sfz_* decisions vs Lean BuildKernel' {
    $exe = Join-Path $root 'tests\formal\build_kernel_conformance.exe'
    & gcc -std=c11 -O2 -Wall -Wextra -Werror (Join-Path $root 'tests\formal\build_kernel_conformance.c') -o $exe
    if ($LASTEXITCODE -ne 0) { return }
    & python (Join-Path $root 'tests\formal\run_build_kernel_conformance.py') $exe "$leanHome\lean.exe"
}
Check 'C conformance harness (ghost ownership)' {
    $exe = Join-Path $root 'tests\formal\core_conformance.exe'
    & gcc -std=c11 -O2 -Wall -Wextra -Werror (Join-Path $root 'tests\formal\core_conformance.c') -o $exe
    if ($LASTEXITCODE -ne 0) { return }
    & $exe
}
Check 'CBMC bounded model checking' {
    & python (Join-Path $root 'tests\cbmc\build_cbmc_harness.py') (Join-Path $root 'tests\cbmc\cbmc_core_generated.c')
    if ($LASTEXITCODE -ne 0) { return }
    Push-Location (Join-Path $root 'tests\cbmc')
    try {
        & "$cbmcHome\cbmc.exe" --gcc --function main --unwind 10 --unwinding-assertions cbmc_core_generated.c | Select-Object -Last 4
    } finally { Pop-Location }
}
Check 'Differential Python oracle vs C' {
    $runner = Join-Path $root 'tests\oracle\trace_runner.exe'
    & gcc -std=c11 -O2 (Join-Path $root 'tests\oracle\trace_runner.c') -o $runner
    if ($LASTEXITCODE -ne 0) { return }
    & python (Join-Path $root 'tests\oracle\run_differential.py') $runner
}
Write-Host 'FORMAL SUITE OK'
