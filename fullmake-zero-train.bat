@echo off
setlocal
cd /d "%~dp0"

echo Building Zero's original C++ trainer...
g++ -O3 -std=c++17 -DNDEBUG -Wall -Wextra -pedantic -march=native -pthread src/zero/zero.cpp -o zero-train.exe -lz
if errorlevel 1 (
  echo.
  echo Trainer build failed.
  pause
  exit /b 1
)

echo.
echo Starting original C++ self-play trainer...
if "%~1"=="" (
  zero-train.exe --selfplay 1000 64 8
) else (
  zero-train.exe --selfplay %*
)
if errorlevel 1 (
  echo.
  echo The C++ trainer returned an error. Skipping conversion.
  pause
  exit /b 1
)

if not exist zero.nn (
  echo.
  echo No zero.nn checkpoint was created. Skipping conversion.
  pause
  exit /b 1
)

echo.
set "CONVERT="
set /p "CONVERT=Convert the trained zero.nn checkpoint to PyTorch zero.pth now? [Y/N]: "
if /I not "%CONVERT%"=="Y" goto done

where python >nul 2>nul
if errorlevel 1 (
  echo Python was not found. Install Python and add it to PATH.
  goto done
)

python -c "import torch" >nul 2>nul
if errorlevel 1 (
  echo PyTorch is missing. Install dependencies with:
  echo python -m pip install -r src/zero/pytorch/requirements.txt
  goto done
)

echo.
echo Converting C++ weights to PyTorch...
python src/zero/pytorch/zero_torch.py import-cpp zero.nn --output zero.pth
if errorlevel 1 (
  echo Conversion failed. Your original zero.nn checkpoint is unchanged.
  goto done
)

echo.
set "EXPORT="
set /p "EXPORT=Export zero.pth to ONNX zero.onnx now? [Y/N]: "
if /I not "%EXPORT%"=="Y" goto done

python -c "import onnx" >nul 2>nul
if errorlevel 1 (
  echo ONNX package is missing. Install dependencies with:
  echo python -m pip install -r src/zero/pytorch/requirements.txt
  goto done
)

echo.
echo Exporting ONNX model...
python src/zero/pytorch/zero_torch.py export zero.pth --output zero.onnx
if errorlevel 1 echo ONNX export failed. zero.pth is still available.

:done
echo.
echo Trainer workflow finished.
pause
