@echo off
call %~dp0..\..\tools\vsenv.bat cmake --build %~dp0..\..\out\k1 --config Release --target kessen1 -- -j 8 -k 0
