@echo off
setlocal
pushd "%~dp0.."

set "viewerLocale=zh-CN"
set "viewerDefine="
set "viewerOutput=build\RevitVersionShow.exe"
if "%~1"=="" goto find_tools
if /i "%~1"=="zh-CN" goto find_tools
if /i "%~1"=="en-US" (
    set "viewerLocale=en-US"
    set "viewerDefine=/DVIEWER_ENGLISH"
    set "viewerOutput=build\RevitVersionShow-en-US.exe"
    goto find_tools
)
echo Usage: scripts\build.cmd [zh-CN^|en-US]
goto failed

:find_tools
set "viewerVsWhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%viewerVsWhere%" (
    echo Visual Studio Installer was not found.
    goto failed
)
for /f "usebackq delims=" %%V in (`"%viewerVsWhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "viewerVsPath=%%V"
if not defined viewerVsPath (
    echo MSVC x64 build tools were not found.
    goto failed
)
call "%viewerVsPath%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto failed

set "viewerObjects=build\%viewerLocale%"
if not exist "%viewerObjects%" mkdir "%viewerObjects%"
rc.exe /nologo /c 65001 /i src %viewerDefine% /fo "%viewerObjects%\Viewer.res" src\Viewer.rc
if errorlevel 1 goto failed

cl.exe /nologo /std:c++20 /utf-8 /EHsc /W4 /WX /O2 /MT /guard:cf /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 %viewerDefine% /Fo%viewerObjects%\ ^
    src\Main.cpp src\RvtReader.cpp "%viewerObjects%\Viewer.res" ^
    /link /SUBSYSTEM:WINDOWS,10.00 /MACHINE:X64 /MANIFEST:NO /guard:cf /CETCOMPAT /OUT:"%viewerOutput%" ^
    ole32.lib uuid.lib shell32.lib comctl32.lib uxtheme.lib user32.lib gdi32.lib
if errorlevel 1 goto failed

popd
exit /b 0

:failed
popd
exit /b 1
