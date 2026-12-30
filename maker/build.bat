@echo off
rem Builds the library and its tests and runs them, at low priority, on at most 4 threads. The game is not touched.
rem   build.bat                     against the folders beside this one
rem   build.bat other\ace             against the live, swap, hash, actions and catalog in there
setlocal
if not defined BT set "BT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set CM=%BT%\Common7\IDE\CommonExtensions\Microsoft\CMake
set "PATH=%CM%\CMake\bin;%CM%\Ninja;%PATH%"
rem ACE_GAME: the path of the game's program. It is only read, by locate_test. Without it that test is left out
set "LIBS=%~1"
if not defined LIBS set LIBS=%~dp0..
if not defined ACE_BUILD set ACE_BUILD=%~dp0build
python -I -B "%~dp0test\run_all.py" "%LIBS%" "%ACE_BUILD%" "%ACE_GAME%"
