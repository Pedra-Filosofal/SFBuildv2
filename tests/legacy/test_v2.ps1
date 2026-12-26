param(
    [string]$Compiler,
    [switch]$Sanitize,
    [switch]$Profiles,
    [switch]$Matrix
)
$ErrorActionPreference = 'Stop'
if (!$Compiler) {
    $name = if ($Sanitize) { 'clang' } else { 'gcc' }
    $found = Get-Command $name -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) {
        $Compiler = $found.Source
    } else {
        $pattern = if ($Sanitize) { 'llvm-mingw-*\bin\clang.exe' } else { 'WinLibs-*\mingw64\bin\gcc.exe' }
        $Compiler = (Get-ChildItem (Join-Path "$env:LOCALAPPDATA\Programs" $pattern) |
                     Sort-Object FullName -Descending | Select-Object -First 1).FullName
    }
}
if (!$Compiler) { throw 'Pass a MinGW compiler path with -Compiler.' }
$compilerPath = (Get-Command $Compiler -CommandType Application | Select-Object -First 1).Source
$sourceRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$instrument = @()
if ($Sanitize) {
    $instrument = @('-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-sanitize-recover=all')
}
$previousPath = $env:Path
$previousCC = $env:CC
try {
    $env:Path = (Split-Path $compilerPath) + ';' + $env:Path
    $env:CC = $compilerPath
    $root = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ("sf-v2-" + [guid]::NewGuid()))
    Write-Host "Test directory $root"

    function Invoke-CheckedProgram([string]$File, [string[]]$Arguments) {
        & $File @Arguments
        if ($LASTEXITCODE -ne 0) { throw "$File failed ($LASTEXITCODE) $Arguments" }
    }
    function Test-Realization([string]$Name, [string[]]$Flags) {
        $dir = New-Item -ItemType Directory -Path (Join-Path $root $Name)
        $exe = Join-Path $dir 'tests.exe'
        $compile = @('-std=c11','-Wall','-Wextra','-Werror') + $Flags + $instrument +
                   @('-I',$sourceRoot,(Join-Path $PSScriptRoot 'test_v2.c'),'-o',$exe)
        Invoke-CheckedProgram $compilerPath $compile
        Invoke-CheckedProgram $exe @($dir.FullName)
        Write-Host "Passed $Name"
    }

    if ($Matrix) {
        foreach ($s in 0..7) {
            foreach ($r in 0..3) {
                Test-Realization "s$s-r$r" @("-DSF_BUILD_SEARCH_MASK=$s","-DSF_BUILD_REDUCTION_MASK=$r")
            }
        }
    } elseif ($Profiles) {
        foreach ($profile in 'BASELINE','SPEED','MEMORY','BALANCED') {
            Test-Realization $profile @('-O2',"-DSF_BUILD_OPTIMIZATION=SF_BUILD_OPT_$profile")
        }
    } else {
        Test-Realization 'default' @('-O2')
    }

    # Keep improvement runs independent of previous engines.
    $header = 'sf_build_v2.h'
    $headerInclude = (Join-Path $sourceRoot $header).Replace('\','/')
    $dir = New-Item -ItemType Directory -Path (Join-Path $root $header)
    Push-Location $dir
    try {
        $null = New-Item -ItemType Directory -Path src
        Set-Content -Encoding ascii -Path recipe.c -Value @"
#define SF_BUILD_IMPLEMENTATION
#include "$headerInclude"
int main(int argc, char **argv) {
    return sf_project_main(argc, argv, (SF_Project){.workers=2});
}
"@
        Set-Content -Encoding ascii -Path src/main.c -Value '#include <stdio.h>','#include "config.h"','int main(void) {return VALUE;}'
        Set-Content -Encoding ascii -Path src/config.h -Value '#define VALUE 0'
        $exe = Join-Path $dir 'recipe.exe'
        Invoke-CheckedProgram $compilerPath (@('-std=c11','-I',$sourceRoot,'recipe.c','-o',$exe) + $instrument)
        $options = @('build','-k','--group-output')
        $previousEap = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'
        $suggestion = (& $exe build --jbos=4 2>&1 | ForEach-Object { "$_" }) -join "`n"
        $suggestionCode = $LASTEXITCODE
        $ErrorActionPreference = $previousEap
        if ($suggestionCode -eq 0 -or $suggestion -notmatch "Did you mean '--jobs=4'\?") {
            throw 'Option typo did not suggest --jobs=4'
        }
        $empty = New-Item -ItemType Directory -Path (Join-Path $dir 'empty-project')
        Push-Location $empty
        try {
            $ErrorActionPreference = 'Continue'
            $first = (& $exe 2>&1 | ForEach-Object { "$_" }) -join "`n"
            $firstCode = $LASTEXITCODE
            $ErrorActionPreference = $previousEap
            if ($firstCode -eq 0 -or $first -notmatch "Create the source directory 'src'" -or
                $first -notmatch "build --help") {
                throw 'First-run diagnostic did not orient an end user'
            }
        } finally { Pop-Location }
        Invoke-CheckedProgram $exe @('plan')
        if (Test-Path app.exe) { throw 'Plan produced an executable' }
        Invoke-CheckedProgram $exe $options
        Invoke-CheckedProgram '.\app.exe' @()
        $stamp = (Get-Item app.exe).LastWriteTimeUtc
        Invoke-CheckedProgram $exe $options
        if ((Get-Item app.exe).LastWriteTimeUtc -ne $stamp) { throw 'Unexpected relink' }
        $before = (Get-Item src/config.h).LastWriteTimeUtc
        Set-Content -Encoding ascii -Path src/config.h -Value '#define VALUE 7'
        (Get-Item src/config.h).LastWriteTimeUtc = $before
        Invoke-CheckedProgram $exe $options
        & .\app.exe
        if ($LASTEXITCODE -ne 7) { throw 'Stale result after same-mtime edit' }
        $product = (Get-FileHash app.exe).Hash
        $checkpoint = (Get-FileHash .sf-build/app.exe.state).Hash
        Set-Content -Encoding ascii -Path src/main.c -Value 'extern int absent_symbol(void);','int main(void) {return absent_symbol();}'
        & $exe @options
        if ($LASTEXITCODE -eq 0) { throw 'A failed link reported success' }
        if ((Get-FileHash app.exe).Hash -ne $product -or
            (Get-FileHash .sf-build/app.exe.state).Hash -ne $checkpoint) {
            throw 'A failed link changed the previous executable or checkpoint'
        }
        if (Get-ChildItem -Filter 'app.exe.sf-tmp.*') { throw 'Temporary link product left behind' }
        Set-Content -Encoding ascii -Path src/main.c -Value '#include <stdio.h>','#include "config.h"','int main(void) {return VALUE;}'
        Invoke-CheckedProgram $exe $options
        & .\app.exe
        if ($LASTEXITCODE -ne 7) { throw 'Failed to recover from link error' }
        $local = (& $exe graph --current --local | Out-String)
        if ($LASTEXITCODE -ne 0 -or $local -notmatch '"src/config\.h"' -or
            $local -match 'stdio\.h') {
            throw '--local did not omit external toolchain discoveries'
        }
        Set-Content -Encoding ascii -Path src/main.c -Value 'int main(void) { return ; }'
        & $exe build
        if ($LASTEXITCODE -eq 0) { throw 'A compile error reported success' }
        if (Get-ChildItem '.sf-build/app.exe.objects' -Filter '*.sf-tmp.d' -ErrorAction SilentlyContinue) {
            throw 'Temporary depfile left behind after compile failure'
        }
        Set-Content -Encoding ascii -Path src/main.c -Value '#include <stdio.h>','#include "config.h"','int main(void) {return VALUE;}'
        Invoke-CheckedProgram $exe $options
        Invoke-CheckedProgram $exe @('build','--profile','debug')
        if (!(Test-Path app.debug.exe)) { throw 'Separated profile argument did not select debug' }
        Invoke-CheckedProgram $exe @('clean')
        if (Test-Path app.exe) { throw 'Clean left a product' }
        Write-Host "Passed $header"
    } finally {
        Pop-Location
    }

} finally {
    $env:Path = $previousPath
    $env:CC = $previousCC
}
