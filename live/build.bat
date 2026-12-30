@echo off
rem Builds live/ and runs the test of how native answers are read. Everything else of live/ is tested by facetest\ and actions\
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_LIVE_TESTS=ON >nul || exit /b 1
cmake --build "%~dp0build" -j 4 --target natives_test ace_live ace_live_vise || exit /b 1
"%~dp0build\natives_test.exe" || exit /b 1
