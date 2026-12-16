@echo off
setlocal
cd /d "%~dp0"
g++ -std=c++17 -O2 -Wall -Wextra -municode -mwindows -static -s -finput-charset=UTF-8 -ffile-prefix-map="%CD%"=. Amazons-v4.0-gui.cpp -o Amazons-v4.0-gui.exe -lgdiplus -lgdi32 -ldwmapi
if errorlevel 1 (
    echo Build failed. Please check that MinGW-w64 g++ is available in PATH.
    if not "%1"=="--quiet" pause
    exit /b 1
)
echo Built Amazons-v4.0-gui.exe
if not "%1"=="--quiet" start "" "Amazons-v4.0-gui.exe"
