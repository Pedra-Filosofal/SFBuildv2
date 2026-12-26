# Dot-source this file to use the SFBuildv2 verification toolchains in the current session:
#   . C:\Dev\SFBuildv2\tools\env.ps1
$env:SFBUILDV2_ROOT = Split-Path -Parent $PSScriptRoot
$env:LEAN_HOME = Join-Path $env:SFBUILDV2_ROOT 'toolchains\lean-4.37.1-windows'
$env:CBMC_HOME = Join-Path $env:SFBUILDV2_ROOT 'toolchains\cbmc-6.11.0'
foreach ($toolHome in @($env:LEAN_HOME, $env:CBMC_HOME)) {
    $bin = Join-Path $toolHome 'bin'
    if (-not (Test-Path -LiteralPath $bin)) { throw "Toolchain bin directory not found: $bin" }
    $parts = @($env:Path -split ';' | Where-Object { $_ -and $_ -ne $bin })
    $env:Path = (@($bin) + $parts) -join ';'
}
