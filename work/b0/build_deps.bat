@echo off
rem Low priority, upper 8 of 16 logical cores, 8 jobs (the user is at the PC).
call %~dp0..\..\tools\vsenv.bat cmake --build %~dp0..\..\out\k1 --config Release --target ps2_runtime ps2_iop kzvu kzgs kzspu2 raylib -- -j 8
