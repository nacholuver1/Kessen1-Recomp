@echo off
rem Builds and runs the write-trap test into work\tripwire\test_wtrap.exe (no game data).
setlocal
for %%i in ("%~dp0..") do set "P=%%~fi"
if not exist "%P%\work\tripwire" mkdir "%P%\work\tripwire"
call "%P%\tools\vsenv.bat" cl /nologo /std:c++20 /O2 /EHsc /W4 "%P%\app\k1_wtrap.cpp" "%P%\tools\test_wtrap.cpp" /Fo"%P%\work\tripwire\\" /Fe"%P%\work\tripwire\test_wtrap.exe" || exit /b 1
"%P%\work\tripwire\test_wtrap.exe"
