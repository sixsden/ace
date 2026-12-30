@echo off
rem Checks the finished list, writes what the reader has to answer, builds the reader's test twice (plain and with the address checker) and runs both.
rem At most 4 threads. No window. Start it at low priority.
setlocal
python -I -B "%~dp0test_data.py" %* || exit /b 1
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=Release >nul || exit /b 1
cmake --build "%~dp0build" --parallel 4 || exit /b 1
"%~dp0build\test_patterns.exe" "%~dp0..\generated\ace-patterns.bin" "%~dp0build\expected.txt" || exit /b 1
"%~dp0build\test_patterns_asan.exe" "%~dp0..\generated\ace-patterns.bin" "%~dp0build\expected.txt" || exit /b 1
