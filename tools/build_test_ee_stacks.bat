@echo off
rem Builds and runs the scheduler tests into work\stacks (no game data). Needs a built out\k1 (ps2_runtime.lib).
rem Optional argument: another EeScheduler.cpp to test instead of the toolkit's.
setlocal
for %%i in ("%~dp0..") do set "P=%%~fi"
set "R=%P%\external\PS2Recomp\ps2xRuntime"
set "T=%P%\external\PS2Recomp\ps2xTest"
set "B=%P%\out\k1"
set "F=%P%\external\ffmpeg"
set "O=%P%\work\stacks\build"
set "SCHED=%~1"
if not defined SCHED set "SCHED=%R%\src\lib\Kernel\EeScheduler.cpp"
if not exist "%O%" mkdir "%O%"
call "%P%\tools\vsenv.bat" cl /nologo /std:c++20 /O2 /EHsc /MD /DNDEBUG /DGRAPHICS_API_OPENGL_33 /DPLATFORM_DESKTOP /DPS2X_ENABLE_IOP_RPC_TRACE=1 /DPS2X_HAS_FFMPEG=1 /DPS2_RUNTIME_LOGS=1 /I "%R%\include" /I "%R%\src\lib" /I "%R%\src\lib\Kernel" /I "%T%\include" /I "%P%\external\_deps\raylib-src\src" /I "%P%\external\PS2Recomp\ps2xIOP\include" /I "%F%\include" "%P%\tools\test_ee_stacks_main.cpp" "%T%\src\ps2_runtime_interrupt_tests.cpp" "%T%\src\test_function_table.cpp" "%SCHED%" /Fo"%O%\\" /Fe"%O%\test_ee_stacks.exe" /link /STACK:8388608 "%B%\external\PS2Recomp\ps2xRuntime\Release\ps2_runtime.lib" "%B%\external\PS2Recomp\ps2xIOP\Release\ps2_iop.lib" "%B%\_deps\raylib-build\raylib\Release\raylib.lib" "%F%\bin\avcodec.lib" "%F%\bin\avformat.lib" "%F%\bin\avutil.lib" "%F%\bin\swresample.lib" "%F%\bin\swscale.lib" bcrypt.lib secur32.lib ws2_32.lib user32.lib advapi32.lib ole32.lib shell32.lib gdi32.lib opengl32.lib winmm.lib || exit /b 1
set "PATH=%F%\bin;%PATH%"
"%O%\test_ee_stacks.exe"
