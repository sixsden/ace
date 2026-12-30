@echo off
rem Builds the library and its tests and runs them. "build.bat full" also runs the long comparison with SaveGarage.
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_SWAP_TESTS=ON >nul || exit /b 1
cmake --build "%~dp0build" || exit /b 1
if "%1"=="only" exit /b 0
"%~dp0build\swap_test.exe" || exit /b 1
"%~dp0build\live_test.exe" || exit /b 1
if "%1"=="full" (python -I -B "%~dp0test\diff_test.py" full || exit /b 1) else (python -I -B "%~dp0test\diff_test.py" || exit /b 1)
