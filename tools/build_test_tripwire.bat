@echo off
rem Builds and runs the model tripwire test into work\tripwire\test_tripwire.exe (no game data).
setlocal
for %%i in ("%~dp0..") do set "P=%%~fi"
if not exist "%P%\work\tripwire" mkdir "%P%\work\tripwire"
call "%P%\tools\vsenv.bat" cl /nologo /std:c++20 /O2 /EHsc /W4 "%P%\app\k1_tripwire.cpp" "%P%\tools\test_tripwire.cpp" /Fo"%P%\work\tripwire\\" /Fe"%P%\work\tripwire\test_tripwire.exe" || exit /b 1
"%P%\work\tripwire\test_tripwire.exe"
