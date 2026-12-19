@echo off
rem Kessen I stage B0: configure (no downloads: raylib/imgui/rlImGui/ffmpeg come from local copies).
call E:\Kessen\k1proj\tools\vsenv.bat cmake -S E:\Kessen\k1proj -B E:\Kessen\k1proj\out\k1 -G "Ninja Multi-Config" -DCMAKE_CONFIGURATION_TYPES=Release -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_RAYLIB=E:/Kessen/k1proj/external/_deps/raylib-src -DFETCHCONTENT_SOURCE_DIR_IMGUI=E:/Kessen/k1proj/external/_deps/imgui-src -DFETCHCONTENT_SOURCE_DIR_RLIMGUI=E:/Kessen/k1proj/external/_deps/rlimgui-src -DPS2X_FFMPEG_LOCAL_DIR=E:/Kessen/k1proj/external/ffmpeg
