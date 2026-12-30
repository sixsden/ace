@echo off
rem Builds the library and the test tools into codes\build.
rem   build.bat         build
rem   build.bat test    build, then run every differential test against ref\save-garage
rem   build.bat asan    the same as test, built with the address sanitizer (into codes\build\asan)
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
set "OUT=%~dp0build"
set ASAN=OFF
if /i "%~1"=="asan" set "OUT=%~dp0build\asan"
if /i "%~1"=="asan" set ASAN=ON
cmake -S "%~dp0." -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_CODES_ASAN=%ASAN% >nul || exit /b 1
cmake --build "%OUT%" || exit /b 1
if "%~1"=="" exit /b 0
ctest --test-dir "%OUT%" --output-on-failure
