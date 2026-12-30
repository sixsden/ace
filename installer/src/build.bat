@echo off
rem build.bat <dist folder> ["label"] [vise.zip]     makes ..\dist\Ace-Installer.exe
rem build.bat test <dist folder>                     builds and runs the tests in ..\sandbox
rem   <dist folder>   the seven files of Ace
rem   label           what the installer calls this Ace, for example "30 December 2026"
rem   vise.zip        optional: the official VISE-Runner-Bundle ZIP goes inside, then nothing has to be downloaded
rem   This folder has to be installer\src: build, dist and sandbox are made beside it, and the tests only run in a folder installer\sandbox.
rem   set ACE_PREVIEW=0 for the final build. Without it the installer says "preview".
setlocal
set BT=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%BT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "S=%~dp0"
set "B=%~dp0..\build"
set "D=%~dp0..\dist"
if not exist "%B%" mkdir "%B%"
set "CORE=%S%core\base.cpp %S%core\json.cpp %S%core\engine.cpp %S%core\ports.cpp %S%core\ace.cpp %S%core\zip.cpp %S%core\vise.cpp %S%core\installer.cpp %S%core\payload.cpp %S%core\net.cpp %S%core\news.cpp"
set "LIBS=bcrypt.lib cabinet.lib winhttp.lib rstrtmgr.lib shell32.lib ole32.lib user32.lib version.lib advapi32.lib shlwapi.lib"
set "FLAGS=/nologo /std:c++20 /EHsc /utf-8 /W4 /permissive- /MT /O1 /DUNICODE /D_UNICODE /MP2"
if "%1"=="test" goto test

set "DIST=%~f1"
if "%~1"=="" (echo Usage: build.bat ^<dist folder^> ["label"] [vise.zip] & exit /b 2)
set "LABEL=%~2"
if "%LABEL%"=="" set "LABEL=30 December 2026"
if "%ACE_PREVIEW%"=="" set "ACE_PREVIEW=1"
if not exist "%B%\core" mkdir "%B%\core"
cl %FLAGS% /c /Fo"%B%\core\\" %CORE% || exit /b 1
lib /nologo /out:"%B%\core.lib" "%B%\core\*.obj" || exit /b 1
cl %FLAGS% /Fo"%B%\\" /Fe"%B%\pack.exe" "%S%tools\pack.cpp" "%B%\core.lib" %LIBS% || exit /b 1
"%B%\pack.exe" ace "%DIST%" "%LABEL%" %ACE_PREVIEW% "%S%known-builds.txt" "%B%\ace.pak" || exit /b 1
set "P=%S%page"
"%B%\pack.exe" page "%B%\page.pak" "index.html=%P%\index.html" "app.css=%P%\app.css" "app.js=%P%\app.js" "art.js=%P%\art.js" "archivo.ttf=%P%\fonts\archivo.ttf" "jbm.ttf=%P%\fonts\jbm.ttf" "licences/installer.txt=%S%licenses\NOTICE.txt" "licences/ace.txt=%DIST%\ace-NOTICE.txt" "licences/gpl.txt=%DIST%\ace-LICENSE.txt" "licences/vise.txt=%S%licenses\VISE.txt" "licences/fonts.txt=%S%licenses\fonts.txt" || exit /b 1
set "VZ="
if "%~3"=="" goto no_zip
copy /y "%~f3" "%B%\vise.zip" >nul || exit /b 1
set "VZ=/d HAS_VISE"
:no_zip
rc /nologo %VZ% /i "%B%" /i "%S%win" /fo "%B%\app.res" "%S%win\app.rc" || exit /b 1
cl %FLAGS% /Fo"%B%\\" /Fe"%B%\Ace-Installer.exe" "%S%win\main.cpp" "%S%win\web.cpp" "%B%\app.res" "%B%\core.lib" %LIBS% gdi32.lib dwmapi.lib comctl32.lib uuid.lib /link /SUBSYSTEM:WINDOWS /DEPENDENTLOADFLAG:0x800 /MANIFEST:NO /OPT:REF /OPT:ICF || exit /b 1
if not exist "%D%" mkdir "%D%"
copy /y "%B%\Ace-Installer.exe" "%D%\Ace-Installer.exe" >nul || exit /b 1
echo Done: %D%\Ace-Installer.exe
exit /b 0

:test
if not exist "%B%\test" mkdir "%B%\test"
cl %FLAGS% /Fo"%B%\test\\" /Fe"%B%\dummy.exe" "%S%test\dummy.cpp" shell32.lib /link /SUBSYSTEM:WINDOWS || exit /b 1
cl %FLAGS% /Fo"%B%\test\\" /Fe"%B%\tests.exe" "%S%test\tests.cpp" %CORE% %LIBS% || exit /b 1
"%B%\tests.exe" "%~f2" "%B%\dummy.exe" "%S%known-builds.txt" "%~dp0..\sandbox"
exit /b %ERRORLEVEL%
