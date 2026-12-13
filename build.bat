@echo off
rem Build the FlyOS emulator with MinGW + CMake, then run it.
rem   build.bat          build and run
rem   build.bat clean    delete the build folder (also resets the SD card)
setlocal
cd /d "%~dp0"

if /i "%~1"=="clean" (
  if exist build rmdir /s /q build
  echo Cleaned.
  exit /b 0
)

where g++ >nul 2>nul
if errorlevel 1 (
  echo ERROR: g++ not found. Install MinGW-w64 and add its bin folder to PATH.
  goto fail
)
where cmake >nul 2>nul
if errorlevel 1 (
  echo ERROR: cmake not found. Install CMake and add it to PATH.
  goto fail
)
where mingw32-make >nul 2>nul
if errorlevel 1 (
  where ninja >nul 2>nul
  if errorlevel 1 (
    echo ERROR: neither mingw32-make nor ninja found.
    goto fail
  )
  set "GEN=Ninja"
) else (
  set "GEN=MinGW Makefiles"
)

cmake -S . -B build -G "%GEN%" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
if errorlevel 1 goto fail
cmake --build build
if errorlevel 1 goto fail

rem keep the existing SD card so saved files survive rebuilds
if not exist build\sd.img copy /y image\sd.img build\sd.img >nul

echo Starting FlyOS...
start "" build\flyemu.exe
exit /b 0

:fail
echo.
echo Build failed.
pause
exit /b 1
