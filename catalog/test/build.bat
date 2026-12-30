@echo off
rem Builds the reader's test twice, plain and with the address checker, and runs both.
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=Release >nul || exit /b 1
cmake --build "%~dp0build" || exit /b 1
"%~dp0build\test_items.exe" "%~dp0..\generated" || exit /b 1
"%~dp0build\test_items_asan.exe" "%~dp0..\generated" 320 || exit /b 1
