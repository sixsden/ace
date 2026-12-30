@echo off
rem build.bat          builds ace.asi and makes dist\ with exactly the files that go into the game's folder
rem build.bat test     also builds the fake game and runs every test; pictures go to build\shots
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
rem ACE_LIBS and ACE_OUT: other places for the libraries and the results, only for testing copies
if "%ACE_LIBS%"=="" set "ACE_LIBS=%~dp0.."
if "%ACE_OUT%"=="" set "ACE_OUT=%~dp0"
if "%ACE_OUT:~-1%"=="\" set "ACE_OUT=%ACE_OUT:~0,-1%"
set "B=%ACE_OUT%\build"
set "D=%ACE_OUT%\dist"
cmake -S "%~dp0." -B "%B%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_TESTS=ON -DACE_CONNECT=src/connect_actions.cpp "-DACE_LIBS=%ACE_LIBS:\=/%" >nul || exit /b 1
cmake --build "%B%" -j 4 --target ace || exit /b 1
copy /y "%~dp0ace.ini" "%B%\ace.ini" >nul || exit /b 1
copy /y "%~dp0test\demo-items.tsv" "%B%\demo-items.tsv" >nul || exit /b 1
copy /y "%ACE_LIBS%\catalog\generated\ace-items.bin" "%B%\ace-items.bin" >nul || exit /b 1
copy /y "%ACE_LIBS%\hash\generated\ace-hash.bin" "%B%\ace-hash.bin" >nul || exit /b 1
copy /y "%ACE_LIBS%\patterns\generated\ace-patterns.bin" "%B%\ace-patterns.bin" >nul || exit /b 1
if not "%1"=="test" goto dist
cmake --build "%B%" -j 4 --target fake_game chain_test film_test patterns_test pattern_work_test pattern_page_test together_test || exit /b 1
"%B%\lists_test.exe" "%B%" || exit /b 1
"%B%\patterns_test.exe" "%B%" || exit /b 1
"%B%\pattern_work_test.exe" "%B%\pattern-work" "%B%" || exit /b 1
"%B%\together_test.exe" "%B%\together" "%B%" || exit /b 1
"%B%\pattern_page_test.exe" "%B%" "%B%\shots" || exit /b 1
"%B%\fake_game.exe" "%B%\ace-demo.asi" "%B%\ace-empty.asi" "%B%\ace-lists.asi" "%B%\shots" || exit /b 1
"%B%\film_test.exe" "%B%" "%B%\film" || exit /b 1
rem Every part with the live picture, with preview = off, and in a game that knows no cameras
for %%f in (on off blind) do ("%B%\chain_test.exe" "%B%" "%B%\shots" film=%%f || exit /b 1)
:dist
if not exist "%D%" mkdir "%D%"
for %%f in (ace.asi ace.ini ace-items.bin ace-hash.bin ace-patterns.bin) do copy /y "%B%\%%f" "%D%\%%f" >nul || exit /b 1
copy /y "%~dp0..\share\LICENSE" "%D%\ace-LICENSE.txt" >nul || exit /b 1
rem Every notice in one file: Save Garage's own is inside the ones of swap, hash and share
(
    type "%~dp0NOTICE"
    for %%f in ("%~dp0..\ref\vise\LICENSE" "%ACE_LIBS%\swap\NOTICE" "%ACE_LIBS%\hash\NOTICE" "%~dp0..\share\NOTICE" "%ACE_LIBS%\patterns\NOTICE" "%ACE_LIBS%\hash\NOTICE-Z-ROX.md") do (
        echo.
        echo ===============================================================================================================
        echo.
        type %%f
    )
) > "%D%\ace-NOTICE.txt"
rem The files a player gets, once more by themselves: started from a copy of dist\
if "%1"=="test" ("%B%\chain_test.exe" "%B%" "%B%\shots" dist "%D%" || exit /b 1)
echo Done: "%D%"
