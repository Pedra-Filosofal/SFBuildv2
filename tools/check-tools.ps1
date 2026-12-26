# Verifies the pinned verification toolchains and runs their smoke tests.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'env.ps1')
$root = $env:SFBUILDV2_ROOT
$lean = Join-Path $env:LEAN_HOME 'bin\lean.exe'
$cbmc = Join-Path $env:CBMC_HOME 'bin\cbmc.exe'
Write-Host "LEAN_HOME=$env:LEAN_HOME"
Write-Host "CBMC_HOME=$env:CBMC_HOME"
& $lean --version
if ($LASTEXITCODE -ne 0) { throw 'lean --version failed' }
& (Join-Path $env:LEAN_HOME 'bin\lake.exe') --version
if ($LASTEXITCODE -ne 0) { throw 'lake --version failed' }
& $cbmc --version
if ($LASTEXITCODE -ne 0) { throw 'cbmc --version failed' }
$smoke = Join-Path $root 'tests\smoke'
& $lean (Join-Path $smoke 'LeanSmoke.lean')
if ($LASTEXITCODE -ne 0) { throw 'Lean smoke proof failed' }
Push-Location $smoke
try {
    # The Windows CBMC build needs --gcc to select a preprocessor (cl.exe is absent).
    & $cbmc --gcc --function main (Join-Path $smoke 'cbmc_smoke.c') | Select-Object -Last 6
    if ($LASTEXITCODE -ne 0) { throw 'CBMC smoke verification failed' }
} finally { Pop-Location }
Write-Host 'Toolchains OK'
