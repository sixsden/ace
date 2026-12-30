@echo off
rem Builds the library and its tests into share\build.
rem   build.bat         build
rem   build.bat test    build, then run every test (the comparison needs ref\save-garage)
rem   build.bat asan    the same as test, built with the address sanitizer (into share\build\asan)
rem   build.bat table   make generated\garments.inc again from ref\ first, then build
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
set "OUT=%~dp0build"
set ASAN=OFF
if /i "%~1"=="asan" set "OUT=%~dp0build\asan"
if /i "%~1"=="asan" set ASAN=ON
if /i "%~1"=="table" (python -I -B "%~dp0tools\make_tables.py" || exit /b 1)
cmake -S "%~dp0." -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_SHARE_TESTS=ON -DACE_SHARE_ASAN=%ASAN% >nul || exit /b 1
cmake --build "%OUT%" -j 4 || exit /b 1
if /i "%~1"=="test" goto :run
if /i "%~1"=="asan" goto :run
exit /b 0
:run
"%OUT%\share_test.exe" "%~dp0..\hash\generated\ace-hash.bin" "%~dp0..\catalog\generated\ace-items.bin" || exit /b 1
"%OUT%\game_test.exe" "%~dp0..\hash\generated\ace-hash.bin" "%~dp0..\catalog\generated\ace-items.bin" || exit /b 1
"%OUT%\attack_test.exe" "%~dp0..\hash\generated\ace-hash.bin" "%~dp0..\catalog\generated\ace-items.bin" || exit /b 1
python -I -B "%~dp0test\diff_test.py" "%OUT%\share_tool.exe" || exit /b 1
