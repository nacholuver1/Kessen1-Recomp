@echo off
cd /d F:\Kessen\k1proj
call tools\vsenv.bat cmake --build out\k1 --config Release --target kessen1 -- -j 4
