@echo off
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" arm64 >nul 2>&1
if not exist build mkdir build
set F=/nologo /std:c++20 /O2 /MT /EHsc /W3 /DUNICODE /D_UNICODE
cl %F% /LD src\vcam.cpp /Fo:build\ /Fe:build\vcam.dll /link /DEF:src\vcam.def mfplat.lib mf.lib mfuuid.lib mfsensorgroup.lib ole32.lib advapi32.lib ksuser.lib runtimeobject.lib || exit /b 1
cl %F% tools\vcamtest.cpp /Fo:build\ /Fe:build\vcamtest.exe /link mfplat.lib mfuuid.lib mfsensorgroup.lib ole32.lib advapi32.lib || exit /b 1
cl %F% src\main.cpp src\core.cpp src\service.cpp /Fo:build\ /Fe:build\SurfaceCameraPatcher.exe /link /SUBSYSTEM:WINDOWS cfgmgr32.lib setupapi.lib advapi32.lib user32.lib || exit /b 1
cl %F% tools\svctest.cpp /Fo:build\ /Fe:build\svctest.exe || exit /b 1
