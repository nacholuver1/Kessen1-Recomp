@echo off
rem Builds and runs the IOP root-counter model test into work\timerirq2\test_timer_counter.exe (no game data).
setlocal
for %%i in ("%~dp0..") do set "P=%%~fi"
if not exist "%P%\work\timerirq2" mkdir "%P%\work\timerirq2"
call "%P%\tools\vsenv.bat" cl /nologo /std:c++20 /O2 /EHsc /W4 /I "%P%\external\PS2Recomp\ps2xIOP\src\emulator\imports" "%P%\tools\test_timer_counter.cpp" /Fo"%P%\work\timerirq2\\" /Fe"%P%\work\timerirq2\test_timer_counter.exe" || exit /b 1
"%P%\work\timerirq2\test_timer_counter.exe"
