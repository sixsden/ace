@echo off
rem Builds the preview's test plugin, tests the library and the plugin against a pretend game, and puts ace-previewtest.asi in dist\
rem only when every test passed. The game is not touched. "build.bat plugin" skips the tests and leaves dist\ alone.
rem At low priority:  start "" /b /low /wait cmd /c build.bat
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
set B=%~dp0build
cmake -S "%~dp0." -B "%B%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_TESTS=ON >nul || exit /b 1
if "%1"=="plugin" (cmake --build "%B%" --parallel 2 --target ace-previewtest & exit /b)
if "%1"=="only" (cmake --build "%B%" --parallel 4 --target %2 & exit /b)
if exist "%~dp0dist\ace-previewtest.asi" del "%~dp0dist\ace-previewtest.asi"
cmake --build "%B%" --parallel 2 --target ace-previewtest ace-previewtest-fake frame_test state_test plugin_test || exit /b 1
"%B%\frame_test.exe" "%~dp0..\catalog\generated\ace-items.tsv" || exit /b 1
"%B%\state_test.exe" || exit /b 1
"%B%\plugin_test.exe" "%B%\ace-previewtest-fake.asi" "%B%\pictures" || exit /b 1
if not exist "%~dp0dist" mkdir "%~dp0dist"
copy /y "%B%\ace-previewtest.asi" "%~dp0dist\" >nul || exit /b 1
echo dist\ace-previewtest.asi is ready
