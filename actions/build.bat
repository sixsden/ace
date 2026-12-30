@echo off
rem Builds the library and its tests into actions\build.
rem   build.bat         build
rem   build.bat test    build, then run every test against the pretend game (the comparison needs ref\save-garage)
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_ACTIONS_TESTS=ON >nul || exit /b 1
cmake --build "%~dp0build" -j 4 || exit /b 1
if /i not "%~1"=="test" exit /b 0
rem First the strict game, then the one that mends an incomplete piece when it is loaded again
"%~dp0build\actions_test.exe" "%~dp0build\test-files" "%~dp0..\hash\generated\ace-hash.bin" "%~dp0..\catalog\generated\ace-items.bin" "" 24 || exit /b 1
"%~dp0build\actions_test.exe" "%~dp0build\test-files-kind" "%~dp0..\hash\generated\ace-hash.bin" "%~dp0..\catalog\generated\ace-items.bin" "" 24 kind || exit /b 1
rem What is left on after "Take off", against Save Garage's own code
python -I -B "%~dp0test\diff_test.py" "%~dp0build\test-files\removals.txt" || exit /b 1
