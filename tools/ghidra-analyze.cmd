@echo off
rem Imports the dump into a Ghidra project and runs a light auto-analysis (an hour or so).
rem The decompiler-based analyzers are off (tools\ghidra\LightAnalysis.java): with them, a 16 GB
rem heap ran out of memory on this executable.
rem Usage: tools\ghidra-analyze.cmd   (the dump must exist)
setlocal
if not defined JAVA_HOME set "JAVA_HOME=C:\Program Files\Eclipse Adoptium\jdk-25.0.5.10002-hotspot"
if not defined GHIDRA_HOME set "GHIDRA_HOME=%USERPROFILE%\tools\ghidra_12.2_PUBLIC"
set "GHIDRA_HEADLESS_MAXMEM=16G"
set "WORK=%USERPROFILE%\tools\oblivion-gdk"
set "SCRIPTS=%~dp0ghidra"
call "%GHIDRA_HOME%\support\analyzeHeadless.bat" "%WORK%" OblivionGDK -import "%WORK%\OblivionRemastered-WinGDK-dump.exe" -overwrite -scriptPath "%SCRIPTS%" -preScript LightAnalysis.java -max-cpu 7 -analysisTimeoutPerFile 14400 -log "%WORK%\analysis.log" < nul > "%WORK%\headless-console.txt" 2>&1
echo exit %ERRORLEVEL%
