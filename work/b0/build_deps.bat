@echo off
rem Low priority, upper 8 of 16 logical cores, 8 jobs (the user is at the PC).
call F:\Kessen\k1proj\tools\vsenv.bat cmake --build F:\Kessen\k1proj\out\k1 --config Release --target ps2_runtime ps2_iop kzvu kzgs kzspu2 raylib -- -j 8
