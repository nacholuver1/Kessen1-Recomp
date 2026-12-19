@echo off
rem Builds the hd_disc test tool into work\hd8a\test_hd_disc.exe (xxhash from PCSX2's tree, stb_image from raylib's).
setlocal
for %%i in ("%~dp0..") do set "P=%%~fi"
if not exist "%P%\work\hd8a" mkdir "%P%\work\hd8a"
call "%P%\tools\vsenv.bat" cl /nologo /std:c++20 /O2 /EHsc /W3 /I "%P%\app" /I "%P%\external\pcsx2\3rdparty\include" /I "%P%\external\_deps\raylib-src\src\external" "%P%\tools\test_hd_disc.cpp" "%P%\app\hd_disc.cpp" /Fo"%P%\work\hd8a\\" /Fe"%P%\work\hd8a\test_hd_disc.exe"
