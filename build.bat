@echo off
rem Rebuilds SmartHostel.exe from server.c. Needs gcc (MinGW-w64) on PATH.
cd /d "%~dp0"
where gcc >nul 2>nul
if errorlevel 1 (
  echo gcc was not found. Install MinGW-w64, for example from https://winlibs.com
  pause
  exit /b 1
)
gcc -std=gnu99 -O2 -Wall -Wextra server.c -o SmartHostel.exe -static -lws2_32 -lbcrypt
if errorlevel 1 (echo Build failed. Close Smart Hostel first if it is running.) else (echo Built SmartHostel.exe)
pause
