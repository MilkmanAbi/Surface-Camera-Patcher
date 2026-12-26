@echo off
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set "VS=%%i"
if not exist ..\build mkdir ..\build
call :one arm64
call :one arm64_amd64
exit /b
:one
setlocal
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" %1 >nul 2>&1
cl /nologo /std:c++20 /O2 /MT /EHsc /W3 camlist.cpp /Fo:..\build\camlist-%1.obj /Fe:..\build\camlist-%1.exe /link mf.lib mfplat.lib mfuuid.lib ole32.lib oleaut32.lib strmiids.lib cfgmgr32.lib windowsapp.lib
endlocal
exit /b
