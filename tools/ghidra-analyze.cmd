@echo off
rem Imports the dump into a Ghidra project and runs full auto-analysis (takes hours).
rem Usage: tools\ghidra-analyze.cmd   (the dump must exist)
setlocal
if not defined JAVA_HOME set "JAVA_HOME=C:\Program Files\Eclipse Adoptium\jdk-25.0.5.10002-hotspot"
if not defined GHIDRA_HOME set "GHIDRA_HOME=%USERPROFILE%\tools\ghidra_12.2_PUBLIC"
set "GHIDRA_HEADLESS_MAXMEM=16G"
set "WORK=%USERPROFILE%\tools\oblivion-gdk"
call "%GHIDRA_HOME%\support\analyzeHeadless.bat" "%WORK%" OblivionGDK -import "%WORK%\OblivionRemastered-WinGDK-dump.exe" -overwrite -max-cpu 7 -analysisTimeoutPerFile 14400 -log "%WORK%\analysis.log" < nul > "%WORK%\headless-console.txt" 2>&1
echo exit %ERRORLEVEL%
