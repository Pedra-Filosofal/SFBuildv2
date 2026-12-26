@echo off
rem Use in cmd.exe:  call C:\Dev\SFBuildv2\tools\env.cmd
for %%I in ("%~dp0..") do set "SFBUILDV2_ROOT=%%~fI"
set "LEAN_HOME=%SFBUILDV2_ROOT%\toolchains\lean-4.37.1-windows"
set "CBMC_HOME=%SFBUILDV2_ROOT%\toolchains\cbmc-6.11.0"
set "PATH=%LEAN_HOME%\bin;%CBMC_HOME%\bin;%PATH%"
