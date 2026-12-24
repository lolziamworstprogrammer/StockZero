@echo off
setlocal
cd /d "%~dp0"

echo ==========================================
echo          ZERO RESNET TRAINER
echo ==========================================
echo.

set "SIMULATIONS="
set /p "SIMULATIONS=How many simulations per move? "
if not defined SIMULATIONS set "SIMULATIONS=128"

set "GAMES="
set /p "GAMES=How many games? "
if not defined GAMES set "GAMES=100"

set "WORKERS="
set /p "WORKERS=How many workers? "
if not defined WORKERS set "WORKERS=8"

echo.
echo Settings:
echo   Simulations per move: %SIMULATIONS%
echo   Games:                %GAMES%
echo   Workers:              %WORKERS%
echo.

where g++ >nul 2>nul
if errorlevel 1 (
  echo g++ was not found. Add your MinGW UCRT64 bin folder to PATH.
  pause
  exit /b 1
)

where python >nul 2>nul
if errorlevel 1 (
  echo Python was not found. Install Python and add it to PATH.
  pause
  exit /b 1
)

python -c "import torch, google.protobuf" >nul 2>nul
if errorlevel 1 (
  echo Missing Python dependencies. Install them with:
  echo python -m pip install -r src/zero/pytorch/requirements.txt
  pause
  exit /b 1
)

echo Building Zero's self-play exporter...
g++ -O3 -std=c++17 -DNDEBUG -Wall -Wextra -pedantic -march=native -pthread src/zero/zero.cpp -o zero-train.exe -lz
if errorlevel 1 (
  echo.
  echo Build failed.
  pause
  exit /b 1
)

if exist zero-selfplay.jsonl del /q zero-selfplay.jsonl

echo.
echo Generating self-play training data...
zero-train.exe --selfplay-export %GAMES% %SIMULATIONS% %WORKERS% zero-selfplay.jsonl
if errorlevel 1 (
  echo.
  echo Self-play export failed.
  pause
  exit /b 1
)

if not exist zero-selfplay.jsonl (
  echo.
  echo No self-play dataset was created.
  pause
  exit /b 1
)

echo.
echo Training Zero's ResNet...
python src/zero/pytorch/zero_resnet.py train zero-selfplay.jsonl --output zero-resnet.pth --epochs 5 --batch-size 32
if errorlevel 1 (
  echo.
  echo ResNet training failed. The self-play dataset is preserved.
  pause
  exit /b 1
)

echo.
echo Exporting trained weights to Zero's protobuf gzip checkpoint...
python src/zero/pytorch/zero_checkpoint.py export zero-resnet.pth --output zero-resnet.pb.gz
if errorlevel 1 (
  echo.
  echo Checkpoint export failed. zero-resnet.pth is still available.
  pause
  exit /b 1
)

echo.
echo ==========================================
echo Training complete!
echo Created: zero-resnet.pth
echo Created: zero-resnet.pb.gz
echo ==========================================
pause
