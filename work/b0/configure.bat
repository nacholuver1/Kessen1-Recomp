@echo off
rem Kessen I stage B0: configure (no downloads: raylib/imgui/rlImGui/ffmpeg come from local copies).
for %%i in ("%~dp0..\..") do set "K1FWD=%%~fi"
set "K1FWD=%K1FWD:\=/%"
call %~dp0..\..\tools\vsenv.bat cmake -S %~dp0..\.. -B %~dp0..\..\out\k1 -G "Ninja Multi-Config" -DCMAKE_CONFIGURATION_TYPES=Release -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_RAYLIB=%K1FWD%/external/_deps/raylib-src -DFETCHCONTENT_SOURCE_DIR_IMGUI=%K1FWD%/external/_deps/imgui-src -DFETCHCONTENT_SOURCE_DIR_RLIMGUI=%K1FWD%/external/_deps/rlimgui-src -DPS2X_FFMPEG_LOCAL_DIR=%K1FWD%/external/ffmpeg
