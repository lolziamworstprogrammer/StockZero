@echo off
setlocal
C:\msys64\msys2_shell.cmd -defterm -no-start -here -ucrt64 -c "make clean && make pgo EMBED=1 FATHOM=1"
if errorlevel 1 (
  echo Stock build failed.
  pause
  exit /b 1
)
echo Built Stock as stock.exe
pause
