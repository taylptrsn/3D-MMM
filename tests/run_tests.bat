@echo off
REM Build and run the 3D-MMM test suites (unit + integration).
REM Set GXX to your compiler if g++ is not on PATH, e.g.:
REM   set GXX=C:\path\to\mingw64\bin\g++.exe
setlocal
cd /d "%~dp0"

if defined GXX (set "CXXEXE=%GXX%") else (set "CXXEXE=g++")

echo [1/4] Building unit tests...
"%CXXEXE%" -std=c++11 -O2 -static -o test_unit.exe test_unit.cpp || (echo BUILD FAILED & exit /b 1)

echo [2/4] Building integration tests...
"%CXXEXE%" -std=c++11 -O2 -static -o test_integration.exe test_integration.cpp || (echo BUILD FAILED & exit /b 1)

echo [3/4] Ensuring mmm binary exists...
set "MMM=..\mmm.exe"
if not exist "%MMM%" set "MMM=..\build\mmm.exe"
if not exist "%MMM%" (
  "%CXXEXE%" -std=c++11 -O2 -static -o ..\mmm.exe ..\main.cpp || (echo BUILD FAILED & exit /b 1)
  set "MMM=..\mmm.exe"
)

echo [4/4] Running tests...
echo.
echo ===== UNIT TESTS =====
test_unit.exe
set "U=%ERRORLEVEL%"
echo.
echo ===== INTEGRATION TESTS =====
test_integration.exe "%MMM%"
set "I=%ERRORLEVEL%"

echo.
echo ================================
if "%U%"=="0" (if "%I%"=="0" (echo ALL TESTS PASSED & exit /b 0))
echo FAILURES DETECTED: unit=%U% integration=%I%
exit /b 1
