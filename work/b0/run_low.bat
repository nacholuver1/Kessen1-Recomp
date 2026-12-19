@echo off
rem usage: run_low.bat <script.bat> <log>
start "" /low /affinity FF00 /wait cmd /c "%1 > %2 2>&1"
