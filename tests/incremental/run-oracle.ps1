# Horizontal incremental gate: deterministic scenarios + seeded model differential.
param([int]$Seeds = 20, [int]$Steps = 25)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent (Split-Path -Parent $here)
$exe = Join-Path $here 'differential_oracle.exe'
$work = Join-Path $here 'work'
if (Test-Path $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Path $work | Out-Null
try {
    Write-Host '== Compile horizontal differential oracle =='
    & gcc -std=c11 -O2 -Wall -Wextra -Werror (Join-Path $here 'differential_oracle.c') -o $exe
    if ($LASTEXITCODE -ne 0) { throw 'compile failed' }
    Push-Location $work
    try {
        & $exe $Seeds $Steps
        if ($LASTEXITCODE -ne 0) { throw "differential oracle failed (exit $LASTEXITCODE)" }
    } finally { Pop-Location }
} finally {
    if (Test-Path $work) { Remove-Item -LiteralPath $work -Recurse -Force }
}
Write-Host 'INCREMENTAL GATE OK'
