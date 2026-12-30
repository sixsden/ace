@echo off
rem Builds the plugin, tests it against a pretend game and puts ace-facetest.asi in dist\ only when every test passed.
rem The game is not touched. "build.bat plugin" skips the tests and leaves dist\ alone.
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_TESTS=ON >nul || exit /b 1
if "%1"=="plugin" (cmake --build "%~dp0build" --target ace-facetest & exit /b)
cmake --build "%~dp0build" --target ace-facetest ace-facetest-fake face_test restart_test plugin_test user_test || exit /b 1
if exist "%~dp0dist\ace-facetest.asi" del "%~dp0dist\ace-facetest.asi"
"%~dp0build\face_test.exe" "%~dp0build\run-run" || exit /b 1
"%~dp0build\restart_test.exe" "%~dp0build\run-restart" || exit /b 1
"%~dp0build\plugin_test.exe" "%~dp0build\ace-facetest-fake.asi" "%~dp0build\run-plugin" || exit /b 1
"%~dp0build\user_test.exe" "%~dp0build\ace-facetest-fake.asi" "%~dp0build\fake_core.dll" "%~dp0build\run-user" || exit /b 1
if not exist "%~dp0dist" mkdir "%~dp0dist"
copy /y "%~dp0build\ace-facetest.asi" "%~dp0dist\" >nul || exit /b 1
echo dist\ace-facetest.asi is ready
