@echo off
rem Builds the library and its tests into hash\build.
rem   build.bat         build
rem   build.bat test    build, then run every test (the comparison needs ref\save-garage)
rem   build.bat table   make generated\ace-hash.bin again from ref\ and the item list first, then build
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
if /i "%~1"=="table" (python -I -B "%~dp0tools\make_hash_tables.py" || exit /b 1)
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_HASH_TESTS=ON >nul || exit /b 1
cmake --build "%~dp0build" || exit /b 1
if /i not "%~1"=="test" exit /b 0
"%~dp0build\file_test.exe" "%~dp0generated\ace-hash.bin" || exit /b 1
"%~dp0build\live_test.exe" "%~dp0generated\ace-hash.bin" "%~dp0..\catalog\generated\ace-items.bin" || exit /b 1
"%~dp0build\attack_test.exe" "%~dp0generated\ace-hash.bin" "%~dp0..\catalog\generated\ace-items.bin" || exit /b 1
python -I -B "%~dp0test\table_test.py" || exit /b 1
python -I -B "%~dp0test\diff_test.py" || exit /b 1
