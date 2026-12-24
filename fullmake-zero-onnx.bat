@echo off
setlocal
cd /d "%~dp0"
if "%ONNXRUNTIME_DIR%"=="" (
  if "%~1"=="" (
    echo Set ONNXRUNTIME_DIR to your ONNX Runtime package folder.
    echo Example: set ONNXRUNTIME_DIR=C:\onnxruntime-win-x64
    exit /b 1
  )
  set "ONNXRUNTIME_DIR=%~1"
)
if not exist "%ONNXRUNTIME_DIR%\include\onnxruntime_cxx_api.h" (
  echo Could not find onnxruntime_cxx_api.h under "%ONNXRUNTIME_DIR%\include"
  exit /b 1
)
if not exist "%ONNXRUNTIME_DIR%\lib\onnxruntime.lib" (
  echo Could not find onnxruntime.lib under "%ONNXRUNTIME_DIR%\lib"
  exit /b 1
)
g++ -O3 -std=c++17 -DNDEBUG -Wall -Wextra -pedantic -march=native -pthread -DZERO_USE_ONNX -I"%ONNXRUNTIME_DIR%\include" src/zero/zero.cpp -L"%ONNXRUNTIME_DIR%\lib" -lonnxruntime -lz -o zero-onnx.exe
if errorlevel 1 (echo ONNX build failed & exit /b 1)
copy /Y "%ONNXRUNTIME_DIR%\lib\onnxruntime.dll" onnxruntime.dll >nul
if errorlevel 1 echo Warning: copy onnxruntime.dll manually beside zero-onnx.exe or add its folder to PATH.
echo Built zero-onnx.exe
echo Start it and send: setoption name ModelFile value zero.onnx
endlocal
