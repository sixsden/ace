@echo off
rem Builds ace-index.asi, tests it against a pretend game and puts it in dist\ only when every test passed. The game is not touched.
rem "build.bat plugin" skips the tests and leaves dist\ alone. Slow on purpose: everything runs at low priority.
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
set B=%~dp0build
set W=%~dp0build\run
rem The lists are finished in generated\. They are made again only when the inputs are here (BUILD.md)
if exist "%~dp0..\sources" (python -I -B "%~dp0make_data.py" || exit /b 1)
if exist "%~dp0..\sources" (python -I -B "%~dp0models.py" >nul || exit /b 1)
cmake -S "%~dp0." -B "%B%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_TESTS=ON >nul || exit /b 1
if "%1"=="plugin" (start /b /low /wait cmake --build "%B%" -j 2 --target ace-index & exit /b)
if "%1"=="scan" (start /b /low /wait cmake --build "%B%" -j 2 --target ace-index scan_test race_test locate_test & exit /b)
if exist "%~dp0dist\ace-index.asi" del "%~dp0dist\ace-index.asi"
rem "start" does not trigger "||" when the program fails: ask for the errorlevel
start /b /low /wait cmake --build "%B%" -j 2 --target ace-index ace-index-fake scan_test race_test locate_test plugin_test
if errorlevel 1 exit /b 1
start /b /low /wait python -I -B "%~dp0test\run_tests.py"
if errorlevel 1 (echo NOT ready: a test failed, dist\ stays empty & exit /b 1)
if not exist "%~dp0dist" mkdir "%~dp0dist"
copy /y "%B%\ace-index.asi" "%~dp0dist\" >nul || exit /b 1
echo dist\ace-index.asi is ready
