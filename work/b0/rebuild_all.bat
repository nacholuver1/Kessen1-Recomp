@echo off
call "%~dp0configure.bat" || exit /b 1
call "%~dp0build_deps.bat" || exit /b 1
call "%~dp0build_exe.bat" || exit /b 1
