$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$exe = Join-Path $here 'fault_matrix.exe'
$work = Join-Path $here 'work'
if (Test-Path $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Path $work | Out-Null
try {
    & gcc -std=c11 -O1 -g -Wall -Wextra -Werror (Join-Path $here 'fault_matrix.c') -o $exe
    if ($LASTEXITCODE -ne 0) { throw 'fault matrix compile failed' }
    Push-Location $work
    try {
        & $exe
        if ($LASTEXITCODE -ne 0) { throw "fault matrix failed (exit $LASTEXITCODE)" }
    } finally { Pop-Location }
} finally {
    if (Test-Path $work) { Remove-Item -LiteralPath $work -Recurse -Force }
}
Write-Host 'FAULT MATRIX GATE OK'
