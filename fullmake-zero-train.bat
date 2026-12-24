@echo off
cd /d "%~dp0"
g++ -O3 -std=c++17 -DNDEBUG -Wall -Wextra -pedantic -march=native -pthread src/zero/zero.cpp -o zero-train.exe
if errorlevel 1 (echo Trainer build failed & pause & exit /b 1)
if "%~1"=="" (zero-train.exe --selfplay 1000 64 8) else (zero-train.exe --selfplay %*)
pause
