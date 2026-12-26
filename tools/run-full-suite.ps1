# Unified regression gate in SFBuildv2 (formal core + horizontal incremental + legacy functional).
param([int]$Seeds = 20, [int]$Steps = 25, [switch]$SkipLegacy)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$ps = (Get-Process -Id $PID).Path
function RunGate([string]$title, [string[]]$argsList) {
    Write-Host "===== $title ====="
    & $ps -NoProfile -ExecutionPolicy Bypass @argsList
    if ($LASTEXITCODE -ne 0) { throw "$title failed (exit $LASTEXITCODE)" }
}
RunGate 'Formal semantic core' @('-File', (Join-Path $root 'tools\run-formal-suite.ps1'))
RunGate 'Horizontal incremental oracle' @('-File', (Join-Path $root 'tests\incremental\run-oracle.ps1'), '-Seeds', "$Seeds", '-Steps', "$Steps")
RunGate 'Persistence fault matrix' @('-File', (Join-Path $root 'tests\faults\run-faults.ps1'))
if (-not $SkipLegacy) {
    $legacyTmp = Join-Path $root '.tmp-full-legacy'
    if (Test-Path $legacyTmp) { Remove-Item -LiteralPath $legacyTmp -Recurse -Force }
    New-Item -ItemType Directory -Path $legacyTmp | Out-Null
    $oldTemp = $env:TEMP; $oldTmp = $env:TMP
    try {
        $env:TEMP = $legacyTmp; $env:TMP = $legacyTmp
        RunGate 'Legacy functional/incremental suite (GCC)' @('-File', (Join-Path $root 'tests\legacy\test_v2.ps1'), '-Compiler', 'gcc')
    } finally {
        $env:TEMP = $oldTemp; $env:TMP = $oldTmp
        if (Test-Path $legacyTmp) { Remove-Item -LiteralPath $legacyTmp -Recurse -Force }
    }
}
Write-Host 'FULL SUITE OK'
